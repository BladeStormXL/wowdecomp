#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <thread>
#include <vector>
#include "engine/graphics/device/vulkan/Ground.h"
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "tools/gx-vulkan-test/Test.h"

/// The client's own says nothing either.
struct HTEXTURE__ {
    int32_t unused;
};

/// Made-up chunks of ground and what looks at them, for the checks of the ground.
namespace GroundTest {

using namespace GxVk;

using Clock = std::chrono::steady_clock;

inline double MillisecondsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

constexpr uint32_t SIDE = 256;
constexpr float CHUNK = 33.333332f;
/// Pixels of a cell when a chunk fills the picture.
constexpr uint32_t CELL = SIDE / 8;

inline float MapLine(uint32_t number) {
    return 17066.666f - static_cast<float>(number) * CHUNK;
}

/// Always the same numbers, from 0 to 1.
struct Noise {
    uint32_t state = 1;

    float Next() {
        this->state = this->state * 1664525 + 1013904223;
        return static_cast<float>(this->state >> 8) / 16777216.0f;
    }
};

struct Color {
    int32_t red = 0;
    int32_t green = 0;
    int32_t blue = 0;
};

/** A texture of the client, for the ground: it may have no image yet, and gets others. */
struct Picture : HTEXTURE__ {
    Image image;
    /// How often the ground asked for it, and how often it said that a view shows it.
    uint32_t asked = 0;
    uint32_t shown = 0;
};

/** What a chunk is made of, with all the memory a GroundChunk points to. */
struct Source {
    uint32_t number = 0;
    uint32_t row = 512;
    uint32_t column = 512;
    std::array<float, GROUND_HEIGHTS> heights = {};
    std::array<int8_t, GROUND_HEIGHTS * 3> normals = {};
    std::vector<CImVector> colors;
    uint64_t holes = 0;
    std::vector<GroundLayer> layers;
    GroundMix mix = GroundMix::Weights;
    std::vector<uint8_t> weights;
    std::vector<uint8_t> bakedShadow;
    bool showsOverbright = false;

    Source(uint32_t number, uint32_t row, uint32_t column) : number(number), row(row), column(column) {
        for (uint32_t i = 0; i < GROUND_HEIGHTS; i++) {
            this->normals[i * 3 + 2] = 127;
        }
    }

    /// @param weight  the same everywhere; that of the first layer is what is left
    Source& Add(HTEXTURE color, uint8_t weight = 0) {
        GroundLayer layer;
        layer.color = color;

        if (!this->layers.empty()) {
            this->weights.resize(this->weights.size() + GROUND_SQUARE_BYTES, weight);
        }

        this->layers.push_back(layer);
        return *this;
    }

    GroundChunk Chunk() const {
        return { this->number, this->row, this->column, this->heights, this->normals, this->colors, this->holes, this->layers, this->mix, this->weights, this->bakedShadow, this->showsOverbright };
    }
};

/** Looks at a point from far away, without perspective. */
struct Camera {
    C3Vector right = { 0.0f, -1.0f, 0.0f };
    C3Vector up = { 1.0f, 0.0f, 0.0f };
    C3Vector back = { 0.0f, 0.0f, 1.0f };
    /// What the records are relative to, in the world, and the point relative to that.
    C3Vector origin = { 0.0f, 0.0f, 0.0f };
    C3Vector point = { 0.0f, 0.0f, 0.0f };
    /// Yards from the middle of the picture to its border.
    float reach = CHUNK / 2.0f;
    /// All that is within these yards along the view is in the picture.
    static constexpr float DEPTH = 2000.0f;

    /// From above, north up, on the middle of a chunk.
    static Camera Above(uint32_t row, uint32_t column) {
        Camera camera;
        camera.origin = { MapLine(row), MapLine(column), 0.0f };
        camera.point = { -CHUNK / 2.0f, -CHUNK / 2.0f, 0.0f };
        return camera;
    }

    /// The world's directions to right, up and forward.
    GroundMatrix Turn() const {
        const C3Vector axes[3] = { this->right, this->up, -this->back };
        GroundMatrix turn;

        for (uint32_t axis = 0; axis < 3; axis++) {
            turn.m[axis] = axes[axis].x;
            turn.m[4 + axis] = axes[axis].y;
            turn.m[8 + axis] = axes[axis].z;
        }

        // Nobody reads these.
        turn.m[12] = turn.m[3] = 1000.0f;
        return turn;
    }

    /// From the view of an eye to the clip space, y up: the same picture as View. @param eye  in the world
    GroundMatrix ToClip(const C3Vector& eye) const {
        const GroundMatrix turn = this->Turn();
        const C3Vector away = eye - (this->origin + this->point);
        const float scale[3] = { 1.0f / this->reach, 1.0f / this->reach, 1.0f / DEPTH };
        const float middle[3] = { 0.0f, 0.0f, 0.5f };
        GroundMatrix clip;

        for (uint32_t axis = 0; axis < 3; axis++) {
            clip.m[axis * 5] = scale[axis];
            clip.m[12 + axis] = middle[axis] + scale[axis] * (away.x * turn.m[axis] + away.y * turn.m[4 + axis] + away.z * turn.m[8 + axis]);
        }

        return clip;
    }

    ViewGpu View() const {
        const float axes[3][3] = { { this->right.x, this->right.y, this->right.z }, { this->up.x, this->up.y, this->up.z }, { -this->back.x, -this->back.y, -this->back.z } };
        const float place[3] = { this->point.x, this->point.y, this->point.z };
        const float scale[3] = { 1.0f / this->reach, 1.0f / this->reach, 1.0f / DEPTH };
        const float middle[3] = { 0.0f, 0.0f, 0.5f };
        ViewGpu view = {};

        for (uint32_t axis = 0; axis < 3; axis++) {
            const float along = axes[axis][0] * place[0] + axes[axis][1] * place[1] + axes[axis][2] * place[2];

            for (uint32_t i = 0; i < 3; i++) {
                view.viewProjection[i * 4 + axis] = axes[axis][i] * scale[axis];
                view.toView[axis * 4 + i] = axes[axis][i];
            }

            view.viewProjection[12 + axis] = middle[axis] - along * scale[axis];
            view.toView[axis * 4 + 3] = -along;
        }

        view.viewProjection[15] = 1.0f;
        return view;
    }
};

/** The ground, the tables of a frame and the textures of a check. */
class Scene {
    public:
    explicit Scene(Test& test) : m_test(test) {
        this->m_tables.Create(test.context, test.frames);
        this->MakeGround();
        SamplerDesc sampler;
        sampler.mips = true;
        this->m_clamps = test.bindless.Sampler(sampler);
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        this->m_repeats = test.bindless.Sampler(sampler);
        this->m_tables.SetSampler(GXVK_SAMPLER_NUMBERS, this->m_clamps);
        test.MakeTargets(SIDE, SIDE);
    }

    ~Scene() {
        this->m_ground.Destroy();
        this->m_test.frames.Finish();
        this->m_tables.Destroy();
        this->m_test.bindless.RemoveImage(this->m_shadowSlot);

        for (Picture& picture : this->m_pictures) {
            this->m_test.context.DestroyImage(picture.image);
        }
    }

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    void MakeGround() {
        this->m_ground.Create(this->m_test.context, this->m_test.frames, this->m_test.bindless, this->m_test.pipelines,
            [](void*, HTEXTURE texture, bool shown) {
                Picture& picture = *static_cast<Picture*>(texture);
                picture.asked++;
                picture.shown += shown;
                return GroundPicture{ picture.image.view, picture.image.number };
            },
            nullptr);
    }

    /// Gives a texture an image of `side` texels on a side, red first.
    void Fill(Picture& picture, uint32_t side, const std::vector<uint8_t>& texels) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.width = desc.height = side;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        this->m_test.frames.Retire(picture.image);
        picture.image = this->m_test.context.CreateImage(desc);
        const Slice slice = this->m_test.frames.Upload(texels.size(), 16);
        memcpy(slice.data, texels.data(), texels.size());
        const VkCommandBuffer uploads = this->m_test.frames.Uploads();
        Transition(uploads, picture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region = {};
        region.bufferOffset = slice.offset;
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { side, side, 1 };
        vkCmdCopyBufferToImage(uploads, slice.buffer, picture.image.handle, picture.image.layout, 1, &region);
        Transition(uploads, picture.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }

    void Fill(Picture& picture, const Color& color, uint8_t height = 255) {
        this->Fill(picture, 1, { static_cast<uint8_t>(color.red), static_cast<uint8_t>(color.green), static_cast<uint8_t>(color.blue), height });
    }

    /// One without an image: it is loading.
    Picture* AddPicture() { return &this->m_pictures.emplace_back(); }

    Picture* AddPicture(const Color& color, uint8_t height = 255) {
        Picture* const picture = this->AddPicture();
        this->Fill(*picture, color, height);
        return picture;
    }

    /// Four halves of a square of noise would be alike: every texel is another.
    Picture* AddNoise(uint32_t seed) {
        Noise noise = { seed };
        std::vector<uint8_t> texels(32 * 32 * 4);
        std::generate(texels.begin(), texels.end(), [&noise] { return static_cast<uint8_t>(noise.Next() * 255.0f); });
        Picture* const picture = this->AddPicture();
        this->Fill(*picture, 32, texels);
        return picture;
    }

    std::span<const uint32_t> Prepare(const Camera& camera, std::span<const uint32_t> visible) {
        GroundTables tables;
        LightGpu light = this->m_light;
        light.shadow = this->m_hasShadow ? this->m_tables.AddShadow(this->ShadowOf(camera)) : 0;
        tables.view = this->m_tables.Resolve(this->m_tables.AddView(camera.View()));
        tables.light = this->m_hasLight ? this->m_tables.Resolve(this->m_tables.AddLight(light, this->m_locals)) : 0;
        tables.tables = this->m_tables.Root();
        tables.layerSampler = this->m_repeats;
        tables.clampSampler = this->m_clamps;
        GroundView view;
        view.origin = camera.origin;
        view.camera.place = { camera.origin.x + camera.point.x, camera.origin.y + camera.point.y, 100.0f };
        view.camera.turn = camera.Turn();
        view.camera.viewToClip = camera.ToClip(view.camera.place);
        view.lastCamera = view.camera;
        view.lastCamera.place.x += 2.0f;
        view.placeLight = this->m_placeLight;
        view.fogs = this->m_fogs;
        view.time = this->m_time;
        view.width = this->m_width ? this->m_width : this->m_test.color.width;
        view.height = this->m_test.color.height;
        view.hasShadow = light.shadow != 0;
        view.lamps = this->m_hasLight ? static_cast<uint32_t>(this->m_locals.size()) : 0;
        view.lampsOfChunk = this->m_lampsOfChunk;
        view.lightingScale = this->m_lightingScale;
        const TargetFormats targets = { this->m_format ? this->m_format : this->m_test.desc.colorFormat, this->m_test.desc.depthFormat, this->m_test.depth.samples };
        const std::span<const uint32_t> left = this->m_ground.Prepare(view, tables, targets, visible);

        if (this->m_ground.NeedsLighting()) {
            const VkViewport whole = { 0.0f, 0.0f, static_cast<float>(this->m_test.color.width), static_cast<float>(this->m_test.color.height), 0.0f, 1.0f };
            this->m_ground.DrawLighting(this->m_test.frames.Commands(), whole);
        }

        return left;
    }

    /**
     * Shadow maps for the chunk at a row and a column, all four the same one.
     *
     * @param texels  one over the chunk, from the north and the west: 0 in the shadow, 255 in the light
     */
    void SetShadow(uint32_t row, uint32_t column, uint32_t side, const std::vector<uint8_t>& texels) {
        std::vector<uint8_t> reds;

        for (uint8_t texel : texels) {
            reds.insert(reds.end(), { texel, 0, 0, 255 });
        }

        Picture* const picture = this->AddPicture();
        this->Fill(*picture, side, reds);
        this->m_shadowCorner = { MapLine(row), MapLine(column), 0.0f };

        if (!this->m_shadowSlot) {
            this->m_shadowTexture = this->m_tables.CreateTexture();
            this->m_shadowSlot = this->m_test.bindless.AddImage(picture->image.view);
        } else {
            this->m_test.bindless.ReplaceImage(this->m_shadowSlot, picture->image.view);
        }

        this->m_tables.SetTexture(this->m_shadowTexture, this->m_shadowSlot);
        this->m_hasShadow = true;
    }

    /// Draws what was prepared, on blue.
    uint32_t Draw(VkCullModeFlags culling = VK_CULL_MODE_NONE) {
        const VkCommandBuffer commands = this->m_test.BeginPass();
        vkCmdSetCullMode(commands, culling);
        const uint32_t drawn = this->m_ground.Draw(commands);
        vkCmdEndRendering(commands);
        return drawn;
    }

    void EndFrame() {
        this->m_test.frames.Finish();
        this->m_tables.EndFrame();
    }

    /// Frames until all the pipelines a view asks for are there and its chunks are written, 10 seconds at most.
    bool WaitForPipelines(const Camera& camera, std::span<const uint32_t> visible) {
        const auto end = Clock::now() + std::chrono::seconds(10);

        do {
            this->Prepare(camera, visible);
            this->EndFrame();

            if (!this->m_ground.InUse().pipelinesWaiting && !this->m_ground.LeftOut().noPipeline && !this->m_ground.LeftOut().unwritten) {
                return true;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (Clock::now() < end);

        return false;
    }

    /// A frame, once its pipelines are there, read back. @return the chunks drawn
    uint32_t Show(const Camera& camera, std::span<const uint32_t> visible, VkCullModeFlags culling = VK_CULL_MODE_NONE) {
        this->WaitForPipelines(camera, visible);
        this->Prepare(camera, visible);
        const uint32_t drawn = this->Draw(culling);
        this->m_test.ReadBack();
        this->m_tables.EndFrame();
        return drawn;
    }

    uint32_t Show(const Camera& camera, std::initializer_list<uint32_t> visible, VkCullModeFlags culling = VK_CULL_MODE_NONE) {
        return this->Show(camera, std::span(visible.begin(), visible.size()), culling);
    }

    std::vector<uint8_t> Pixels() const { return { this->m_test.readback.mapped, this->m_test.readback.mapped + SIDE * SIDE * 4 }; }

    bool Shows(uint32_t x, uint32_t y, const Color& color, int32_t tolerance = 2) const {
        const uint8_t* const pixel = this->m_test.Pixel(x, y);
        const bool same = abs(pixel[2] - color.red) <= tolerance && abs(pixel[1] - color.green) <= tolerance && abs(pixel[0] - color.blue) <= tolerance;

        if (!same) {
            printf("  pixel %u %u is %u %u %u, not %d %d %d\n", x, y, pixel[2], pixel[1], pixel[0], color.red, color.green, color.blue);
        }

        return same;
    }

    /// The pixels nothing was drawn on.
    uint32_t CountBackground() const {
        uint32_t count = 0;

        for (uint32_t i = 0; i < SIDE * SIDE; i++) {
            const uint8_t* const pixel = this->m_test.Pixel(i % SIDE, i / SIDE);
            count += pixel[0] == 255 && !pixel[1] && !pixel[2];
        }

        return count;
    }

    void SetLight(const LightGpu& light) {
        this->m_light = light;
        this->m_hasLight = true;
    }

    Test& m_test;
    WorldTables m_tables;
    Ground m_ground;
    double m_time = 0.0;
    /// What Prepare says of the target, where a check wants something else than the one Draw has.
    uint32_t m_width = 0;
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    /// Relative to the origin of the camera. They need a light.
    std::vector<LocalLightGpu> m_locals;
    uint32_t m_lampsOfChunk = 3;
    float m_lightingScale = 1.0f;
    /// SetShadow turns it on.
    bool m_hasShadow = false;
    /// What programs of others read. The light of the place says nothing until a check sets it, nor do the fogs.
    GroundLight m_placeLight;
    std::vector<GroundFog> m_fogs = { { .weight = 0.75f }, { .weight = 0.25f } };

    private:
    ShadowGpu ShadowOf(const Camera& camera) const {
        ShadowGpu shadow = {};
        shadow.rule = GXVK_SHADOW_DYNAMIC_BANDS;
        shadow.mapDirection[2] = 1.0f;
        // The filter takes one texel.
        shadow.texelSize = 0.0f;

        for (uint32_t i = 0; i < 4; i++) {
            // West to east, then north to south, both from -1 to 1. Half way between what is in the shadow and what is not.
            shadow.toMap[i][1] = shadow.toMap[i][4] = -2.0f / CHUNK;
            shadow.toMap[i][3] = -1.0f - 2.0f / CHUNK * (camera.origin.y - this->m_shadowCorner.y);
            shadow.toMap[i][7] = -1.0f - 2.0f / CHUNK * (camera.origin.x - this->m_shadowCorner.x);
            shadow.toMap[i][11] = 0.5f;
            shadow.maps[i] = this->m_shadowTexture | GXVK_SAMPLER_NUMBERS << GXVK_TEXTURE_SAMPLER_SHIFT;
        }

        return shadow;
    }

    std::deque<Picture> m_pictures;
    C3Vector m_shadowCorner = { 0.0f, 0.0f, 0.0f };
    uint32_t m_shadowTexture = 0;
    uint32_t m_shadowSlot = 0;
    LightGpu m_light = {};
    bool m_hasLight = false;
    uint32_t m_repeats = 0;
    uint32_t m_clamps = 0;
};

/// Copies the target to a buffer, for a picture that is not the last of its submission.
inline void CopyTarget(Test& test, const Buffer& to) {
    const VkCommandBuffer commands = test.frames.Commands();
    Transition(commands, test.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy region = {};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { SIDE, SIDE, 1 };
    vkCmdCopyImageToBuffer(commands, test.color.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.handle, 1, &region);
}

constexpr uint32_t MIDDLE = SIDE / 2 + 3;

/// Colors no two of which are alike, none with much blue: the background is blue.
constexpr Color COLORS[GROUND_MAX_LAYERS] = { { 200, 40, 20 }, { 20, 200, 60 }, { 90, 90, 100 }, { 240, 220, 10 }, { 10, 120, 80 }, { 160, 10, 90 }, { 60, 230, 30 }, { 120, 60, 0 } };
constexpr uint8_t WEIGHTS[GROUND_MAX_LAYERS] = { 0, 40, 25, 50, 30, 20, 35, 15 };
constexpr uint8_t LAYER_HEIGHTS[GROUND_MAX_LAYERS] = { 128, 255, 64, 200, 230, 100, 180, 250 };

/// Ground that goes up and down. @param change  each chunk has its heights wrong by that much at most
inline Source MakeHills(uint32_t number, uint32_t row, uint32_t column, uint32_t rowInScene, uint32_t columnInScene, HTEXTURE const (&pictures)[4], float change) {
    Source source(number, row, column);
    Noise noise = { rowInScene * 64 + columnInScene + 1 };
    const float wrong = (noise.Next() - 0.5f) * 2.0f * change;

    for (uint32_t i = 0; i < GROUND_HEIGHTS; i++) {
        const bool centre = i % 17 > 8;
        const float x = static_cast<float>(rowInScene * 8 + i / 17) + (centre ? 0.5f : 0.0f);
        const float y = static_cast<float>(columnInScene * 8 + (centre ? i % 17 - 9 : i % 17)) + (centre ? 0.5f : 0.0f);
        source.heights[i] = std::sin(x * 0.7f) * std::cos(y * 0.5f) * 1.5f + wrong;
        source.normals[i * 3] = static_cast<int8_t>(std::cos(x * 0.7f) * 60.0f);
        source.normals[i * 3 + 1] = static_cast<int8_t>(std::sin(y * 0.5f) * 60.0f);
        source.normals[i * 3 + 2] = 100;
    }

    for (HTEXTURE picture : pictures) {
        source.Add(picture);
        source.layers.back().heightScale = 1.0f;
        source.layers.back().heights = picture;
    }

    std::generate(source.weights.begin(), source.weights.end(), [&noise] { return static_cast<uint8_t>(noise.Next() * 85.0f); });
    source.mix = GroundMix::Heights;
    return source;
}

/// @param pictures  filled with noise without blue, so that the background is seen
inline void MakePictures(Scene& scene, HTEXTURE (&pictures)[4]) {
    for (uint32_t i = 0; i < 4; i++) {
        pictures[i] = scene.AddNoise(i + 1);
    }
}

inline LightGpu MakeSun() {
    LightGpu light = {};
    light.rule = GXVK_LIGHT_TINTED;
    light.sunDirection[0] = -0.6f;
    light.sunDirection[2] = -0.8f;
    std::fill_n(light.sunColor, 3, 0.5f);
    std::fill_n(light.ambient, 3, 0.3f);
    light.fogOffset = 1.0f;
    return light;
}

/// @return the pixels that differ by more than `tolerance` in a channel
inline uint32_t CountDifferent(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int32_t tolerance) {
    uint32_t count = 0;

    for (size_t i = 0; i < a.size(); i += 4) {
        count += abs(a[i] - b[i]) > tolerance || abs(a[i + 1] - b[i + 1]) > tolerance || abs(a[i + 2] - b[i + 2]) > tolerance;
    }

    return count;
}

} // namespace GroundTest
