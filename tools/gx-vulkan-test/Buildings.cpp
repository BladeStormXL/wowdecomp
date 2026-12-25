// The newer buildings drawn by the programs of the player's files (Buildings.h). The checks work on files made here, with one small program
// for each stage that shows what it is asked for; with the folder of a player's files on the command line every program the buildings may
// choose is drawn with too.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <thread>
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/vulkan/Buildings.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;

extern uint32_t s_logLines;

namespace {

namespace fs = std::filesystem;
namespace Modern = ModernPrograms;
using Modern::Stage;
using ModernProgramsTest::Bytes;
using Clock = std::chrono::steady_clock;
using Files = std::map<std::string, Bytes>;

constexpr uint32_t SIDE = 64;

const char* const VERTEX = R"(
cbuffer Places : register(b1) { float4 firstSet[2]; float4 secondSet[2]; float4 plane; float4 toView[3]; float4 previous[3]; float4 fade; };
cbuffer Projection : register(b4) { float4 toClip[4]; };
struct In {
    float3 position : P0; float3 normal : P1; float4 first : P2; float4 second : P3; float2 one : P4; float2 two : P5; float2 three : P6; float2 four : P7; float4 weights : P8;
};
struct Out { float4 position : SV_Position; float4 first : A; float4 second : B; float4 onetwo : C; float4 threefour : D; float4 weights : E; float3 normal : F; };
Out main(In input) {
    float4 place = float4(input.position, 1);
    float4 view = float4(dot(toView[0], place), dot(toView[1], place), dot(toView[2], place), 1);
    Out result;
    result.position = float4(dot(toClip[0], view), dot(toClip[1], view), dot(toClip[2], view), dot(toClip[3], view));
    result.first = input.first;
    result.second = input.second;
    float4 one = float4(input.one, 0, 1);
    float4 two = float4(input.two, 0, 1);
    result.onetwo = float4(dot(firstSet[0], one), dot(firstSet[1], one), dot(secondSet[0], two), dot(secondSet[1], two));
    result.threefour = float4(input.three, input.four);
    result.weights = input.weights;
    result.normal = input.normal;
    return result;
}
)";

/// What it shows is the first number of the tint; the second one says which picture.
const char* const PIXEL = R"(
cbuffer Material : register(b2) { float4 before[5]; float4 tint; };
cbuffer Light : register(b8) { float4 ambient[3]; };
Texture2D t0 : register(t0); Texture2D t1 : register(t1); Texture2D t2 : register(t2); Texture2D t3 : register(t3); Texture2D t4 : register(t4);
Texture2D t17 : register(t17); Texture2D t18 : register(t18); Texture2D t19 : register(t19); Texture2D t20 : register(t20);
Texture3D volume : register(t24);
Texture2DArray sun : register(t6);
struct Lamp { float4 rows[12]; };
StructuredBuffer<Lamp> lamps : register(t21);
Buffer<uint> cells : register(t22);
SamplerState repeats : register(s0);
struct In { float4 position : SV_Position; float4 first : A; float4 second : B; float4 onetwo : C; float4 threefour : D; float4 weights : E; float3 normal : F; };
float4 Picture(uint number, float2 at) {
    switch (number) {
        case 0: return t0.Sample(repeats, at);
        case 1: return t1.Sample(repeats, at);
        case 2: return t2.Sample(repeats, at);
        case 3: return t3.Sample(repeats, at);
        case 4: return t4.Sample(repeats, at);
        case 5: return t17.Sample(repeats, at);
        case 6: return t18.Sample(repeats, at);
        case 7: return t19.Sample(repeats, at);
        default: return t20.Sample(repeats, at);
    }
}
float4 main(In input) : SV_Target {
    switch ((uint)tint.x) {
        case 0: return Picture((uint)tint.y, input.onetwo.xy);
        case 1: return input.first;
        case 2: return float4(input.first.a, input.second.a, 0, 1);
        case 3: return input.weights;
        case 4: return float4(input.threefour.xyz, 1);
        case 5: return float4(input.onetwo.zw, input.normal.z, 1);
        case 6: return float4(volume.Sample(repeats, float3(0.5, 0.5, 0.5)).rgb, 1);
        case 7: { uint count = cells[0]; return float4(count / 8.0, lamps[cells[count]].rows[7].w / 8.0, cells[33 * 3455 + 32], 1); }
        case 8: return Picture((uint)tint.y, input.onetwo.xy).aaaa;
        case 9: return float4(ambient[0].rgb, tint.z);
        case 11: return float4(sun.Load(int4(input.position.xy, tint.y, 0)).rrr, 1);
        default: return float4(tint.yz, 0, 0.5);
    }
}
)";

/// The first number of the tint, for PIXEL.
enum Shown : uint32_t { PICTURE, FIRST_COLOUR, ALPHAS, WEIGHTS, THIRD_SET, SECOND_SET, VOLUME, LAMPS, PICTURE_ALPHA, AMBIENT, TINT, SUN };

double MillisecondsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

std::shared_ptr<TranslatedPrograms> MakePrograms(const Files& files) {
    return std::make_shared<TranslatedPrograms>(
        [files](const std::string& name, size_t most, std::vector<std::byte>& bytes) {
            const auto found = files.find(name);
            bytes = found != files.end() && found->second.size() <= most ? found->second : Bytes();
            return !bytes.empty();
        },
        std::string());
}

std::vector<Modern::BuildingQuality> Qualities() {
    std::vector<Modern::BuildingQuality> all;

    for (uint32_t bits = 0; bits < 32; bits++) {
        Modern::BuildingQuality& quality = all.emplace_back();
        quality.shadows = quality.occlusion = bits & 1;
        quality.localLights = bits & 2;
        quality.lightCells = bits & 4;
        quality.fullLight = bits & 8;
        quality.fogs = bits & 16;
    }

    return all;
}

Modern::BuildingWays CellWays() {
    return { Modern::BuildingLightSource::Cells, false };
}

/// A file with the same program at every entry a building may choose.
Bytes MakeFile(Stage stage, const Bytes& program) {
    std::set<uint32_t> chosen;

    for (const Modern::BuildingQuality& quality : Qualities()) {
        for (Modern::BuildingBlend blend : { Modern::BuildingBlend::Opaque, Modern::BuildingBlend::Blended }) {
            for (bool unfogged : { false, true }) {
                for (bool maps : { false, true }) {
                    Modern::ProgramPair pair;
                    Modern::ChooseBuildingPrograms({ 0, blend, unfogged, quality, { Modern::BuildingLightSource::Cells, maps } }, pair);
                    chosen.insert(stage == Stage::Vertex ? pair.vertex.entry : pair.pixel.entry);
                }
            }
        }
    }

    std::vector<uint32_t> entries(*chosen.rbegin() + 1, ModernProgramsTest::NO_PROGRAM);

    for (uint32_t entry : chosen) {
        entries[entry] = 0;
    }

    return ModernProgramsTest::MakeContainer({ program }, entries);
}

struct Pixel {
    int32_t red = 0;
    int32_t green = 0;
    int32_t blue = 0;
    int32_t alpha = 255;
};

/// One wall that fills the picture, and what it is drawn with.
struct Wall {
    Modern::BuildingMaterial material;
    Modern::BuildingLight light;
    BuildingItem item;

    void Show(Shown shown, float second = 0.0f, float third = 0.0f) { this->material.tint = { static_cast<float>(shown), second, third }; }
};

class Scene {
    public:
    Scene(Test& test, std::shared_ptr<TranslatedPrograms> programs) : m_test(test) {
        test.MakeTargets(SIDE, SIDE);
        this->m_buildings.Create(test.context, test.frames, test.bindless, test.pipelines, std::move(programs));
        // Each texel has a colour of its own to its edge.
        SamplerDesc sampler;
        sampler.mag = sampler.min = VK_FILTER_NEAREST;
        this->m_picture.frame.clampBothSampler = this->m_picture.frame.frame.clampSampler = test.bindless.Sampler(sampler);
        sampler.wrapU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        this->m_picture.frame.clampVSampler = test.bindless.Sampler(sampler);
        sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        this->m_picture.frame.frame.layerSampler = test.bindless.Sampler(sampler);
        sampler.wrapU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        this->m_picture.frame.clampUSampler = test.bindless.Sampler(sampler);
        this->m_picture.frame.frame.width = this->m_picture.frame.frame.height = SIDE;
        this->m_picture.frame.frame.shadowMask = 0;
        this->m_picture.frame.frame.light0 = this->m_picture.frame.frame.light1 = this->m_picture.frame.frame.fogGrid = Bindless::BLACK_SLOT;
        this->m_picture.ways = CellWays();
        this->m_picture.places = this->m_places;
        this->MakeVertices();
    }

    ~Scene() {
        this->m_test.frames.Finish();
        this->m_buildings.Destroy();

        for (Image& image : this->m_images) {
            this->m_test.context.DestroyImage(image);
        }

        for (Buffer* const buffer : { &this->m_vertices, &this->m_colours, &this->m_layers, &this->m_indices }) {
            this->m_test.context.DestroyBuffer(*buffer);
        }
    }

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    /// A square from -1 to 1 whose first set of coordinates goes from 0 to 2, the second is 0.25 and 0.75.
    void MakeVertices() {
        const VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        const auto make = [&](size_t bytes) { return this->m_test.context.CreateBuffer(bytes, usage, BufferMemory::Upload, "Walls"); };
        BuildingVertexGpu vertices[4] = {};
        uint32_t colours[5] = {};
        BuildingLayersVertex layers[4] = {};

        for (uint32_t i = 0; i < 4; i++) {
            const float x = i & 1 ? 1.0f : -1.0f;
            const float y = i & 2 ? 1.0f : -1.0f;
            vertices[i] = { { x, y, 0.0f }, { 0.0f, 0.0f, 1.0f }, 0x80402010, 0x33000000, { { x + 1.0f, y + 1.0f }, { 0.25f, 0.75f } } };
            colours[i + 1] = 0x20304050;
            layers[i] = { { { 0.5f, 0.25f }, { 0.125f, 0.0f } }, CImVector(0x10, 0x20, 0x30, 0x40) };
        }

        const uint16_t indices[6] = { 0, 1, 2, 2, 1, 3 };
        this->m_vertices = make(sizeof(vertices));
        this->m_colours = make(sizeof(colours));
        this->m_layers = make(sizeof(layers));
        this->m_indices = make(sizeof(indices));
        memcpy(this->m_vertices.mapped, vertices, sizeof(vertices));
        memcpy(this->m_colours.mapped, colours, sizeof(colours));
        memcpy(this->m_layers.mapped, layers, sizeof(layers));
        memcpy(this->m_indices.mapped, indices, sizeof(indices));
    }

    BuildingStream Colours() const { return { this->m_colours.handle, sizeof(uint32_t), sizeof(uint32_t) }; }
    BuildingStream ColoursOfVertices() const { return { this->m_vertices.handle, offsetof(BuildingVertexGpu, firstColour), sizeof(BuildingVertexGpu) }; }
    BuildingStream Layers() const { return { this->m_layers.handle, 0, sizeof(BuildingLayersVertex) }; }

    /// @return its slot; two texels across, of one row each
    uint32_t AddImage(Pixel left, Pixel right) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.width = 2;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        Image& image = this->m_images.emplace_back(this->m_test.context.CreateImage(desc));
        const Slice slice = this->m_test.frames.Upload(8, 16);
        const VkCommandBuffer uploads = this->m_test.frames.Uploads();

        const int32_t texels[8] = { left.red, left.green, left.blue, left.alpha, right.red, right.green, right.blue, right.alpha };
        std::transform(texels, texels + 8, slice.data, [](int32_t value) { return static_cast<uint8_t>(value); });
        Transition(uploads, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region = {};
        region.bufferOffset = slice.offset;
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { 2, 1, 1 };
        vkCmdCopyBufferToImage(uploads, slice.buffer, image.handle, image.layout, 1, &region);
        Transition(uploads, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        return this->m_test.bindless.AddImage(image.view);
    }

    Wall& AddWall(uint32_t shader = 0) {
        Wall& wall = this->m_walls.emplace_back();
        wall.material.shader = shader;
        wall.item.building = this;
        wall.item.batch = &wall;
        wall.item.vertices = { this->m_vertices.handle, 0, sizeof(BuildingVertexGpu) };
        wall.item.indices = this->m_indices.handle;
        wall.item.indexCount = 6;
        return wall;
    }

    uint32_t Prepare(std::span<Wall* const> walls) {
        std::vector<BuildingItem> items;

        for (Wall* const wall : walls) {
            items.push_back(wall->item);
            items.back().material = &wall->material;
            items.back().light = &wall->light;
        }

        const Clock::time_point start = Clock::now();
        const uint32_t drawn = this->m_buildings.Prepare(this->m_picture, { this->m_test.desc.colorFormat, this->m_test.desc.depthFormat, this->m_test.depth.samples }, items);
        this->m_worst = std::max(this->m_worst, MillisecondsSince(start));

        if (this->m_buildings.NeedsSunMaps()) {
            this->m_buildings.DrawSunMaps(this->m_test.frames.Commands());
        }

        return drawn;
    }

    void Draw(uint32_t count) {
        const VkCommandBuffer commands = this->m_test.BeginPass();
        this->m_buildings.Begin(commands);

        for (uint32_t i = 0; i < count; i++) {
            this->m_buildings.Draw(commands, i);
        }

        vkCmdEndRendering(commands);
    }

    /// Frames until all of them are drawn, 20 seconds at most.
    bool WaitUntilDrawn(std::span<Wall* const> walls) {
        const Clock::time_point start = Clock::now();
        this->m_frames = 0;
        this->m_worst = 0.0;

        while (MillisecondsSince(start) < 20000.0) {
            this->m_frames++;

            if (this->Prepare(walls) == walls.size()) {
                this->m_waited = MillisecondsSince(start);
                return true;
            }

            this->m_test.frames.Submit();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return false;
    }

    /// Draws the walls one over the other. @return the pixel in the middle of the picture, or at a place of it
    Pixel Show(std::span<Wall* const> walls, uint32_t x = SIDE / 2, uint32_t y = SIDE / 2) {
        this->m_lacked = !this->WaitUntilDrawn(walls);
        this->Draw(static_cast<uint32_t>(walls.size()));
        this->m_test.ReadBack();
        return this->At(x, y);
    }

    Pixel Show(Wall& wall, uint32_t x = SIDE / 2, uint32_t y = SIDE / 2) {
        Wall* const walls[] = { &wall };
        return this->Show(walls, x, y);
    }

    Pixel At(uint32_t x, uint32_t y) const {
        const uint8_t* const pixel = this->m_test.Pixel(x, y);
        return { pixel[2], pixel[1], pixel[0], pixel[3] };
    }

    Test& m_test;
    Buildings m_buildings;
    BuildingPicture m_picture;
    std::array<Modern::BuildingPlacement, 4> m_places = {};
    std::deque<Wall> m_walls;
    std::deque<Image> m_images;
    Buffer m_vertices;
    Buffer m_colours;
    Buffer m_layers;
    Buffer m_indices;
    uint32_t m_frames = 0;
    double m_worst = 0.0;
    double m_waited = 0.0;
    bool m_lacked = false;
};

bool Is(const Pixel& pixel, const Pixel& wanted, int32_t apart = 1) {
    const bool same = std::abs(pixel.red - wanted.red) <= apart && std::abs(pixel.green - wanted.green) <= apart && std::abs(pixel.blue - wanted.blue) <= apart && std::abs(pixel.alpha - wanted.alpha) <= apart;

    if (!same) {
        printf("  pixel %d %d %d %d, not %d %d %d %d\n", pixel.red, pixel.green, pixel.blue, pixel.alpha, wanted.red, wanted.green, wanted.blue, wanted.alpha);
    }

    return same;
}

void CheckBegin(Test& test, const Files& files) {
    const uint32_t lines = s_logLines;
    Scene scene(test, MakePrograms(files));
    Wall& wall = scene.AddWall();
    wall.Show(TINT, 1.0f, 0.5f);
    Wall* const walls[] = { &wall };
    const uint32_t first = scene.Prepare(walls);
    const bool waits = !first && scene.m_buildings.LeftOut().loading == 1 && !scene.m_buildings.CanDraw(0);
    scene.Draw(1);
    test.ReadBack();
    const bool nothing = Is(scene.At(SIDE / 2, SIDE / 2), { 0, 0, 255 });
    const bool drawn = scene.WaitUntilDrawn(walls);
    printf("  drawn after %u frames and %.0f ms; the longest Prepare took %.2f ms\n", scene.m_frames, scene.m_waited, scene.m_worst);
    Expect(waits && nothing && drawn && scene.m_buildings.CanDraw(0) && !scene.m_buildings.CanDraw(1), "a wall is left to the caller until its programs and its pipeline are there, and is drawn then");
    Expect(scene.m_worst < 20.0, "nobody waits for them");
    scene.Draw(1);
    test.ReadBack();
    Expect(Is(scene.At(2, 2), { 255, 128, 0, 128 }) && Is(scene.At(SIDE - 2, SIDE - 2), { 255, 128, 0, 128 }) && s_logLines == lines, "it covers its place in the picture");

    for (uint32_t shader : { 10u, 14u, 22u, 25u, 4000u }) {
        wall.material.shader = shader;
        scene.Prepare(walls);
        test.frames.Submit();

        if (scene.m_buildings.LeftOut().otherShader != 1 || scene.m_buildings.CanDraw(0)) {
            Expect(false, "windows on water, parallax and shaders of later files are left to the caller");
            return;
        }
    }

    Expect(true, "windows on water, parallax and shaders of later files are left to the caller");
    wall.material.shader = 0;
    wall.item.hasPictures = false;
    scene.Prepare(walls);
    Expect(scene.m_buildings.LeftOut().noPictures == 1 && !scene.m_buildings.CanDraw(0), "so is a wall whose pictures are on their way");
    test.frames.Submit();
}

void CheckVertices(Test& test, const Files& files) {
    Scene scene(test, MakePrograms(files));
    Wall& wall = scene.AddWall();
    wall.Show(ALPHAS);
    const bool room = Is(scene.Show(wall), { 0, 51, 0 });
    wall.item.isOutside = true;
    const bool outside = Is(scene.Show(wall), { 255, 51, 0 });
    wall.Show(FIRST_COLOUR);
    Expect(room && outside && Is(scene.Show(wall), { 0, 0, 0 }), "vertices without first colours are black, with an alpha of 1 outside and of 0 in a room");
    wall.item.firstColours = scene.ColoursOfVertices();
    const bool own = Is(scene.Show(wall), { 0x40, 0x20, 0x10, 0x80 });
    wall.item.firstColours = scene.Colours();
    Expect(own && Is(scene.Show(wall), { 0x30, 0x40, 0x50, 0x20 }), "they come from the vertices, or from a list of their own where these were changed");
    wall.Show(WEIGHTS);
    const bool noWeights = Is(scene.Show(wall), { 255, 0, 0, 0 });
    wall.Show(THIRD_SET);
    const bool noCoordinates = Is(scene.Show(wall), { 0, 0, 0 });
    Expect(noWeights && noCoordinates, "without a second stream the first layer has all the weight, and the last coordinates are 0");
    wall.item.layers = scene.Layers();
    const bool coordinates = Is(scene.Show(wall), { 128, 64, 32 });
    wall.Show(WEIGHTS);
    Expect(coordinates && Is(scene.Show(wall), { 0x30, 0x20, 0x10, 0x40 }), "with one, both are its own");
    wall.Show(SECOND_SET);
    Expect(Is(scene.Show(wall), { 64, 191, 255 }), "the normal and the second coordinates come from the vertices");
    wall.material.shift[1] = { 0.5f, -0.25f };
    Expect(Is(scene.Show(wall), { 191, 128, 255 }), "coordinates that moved have a block of their own");
}

void CheckPictures(Test& test, const Files& files) {
    Scene scene(test, MakePrograms(files));
    Wall& wall = scene.AddWall(23);
    bool right = true;

    for (uint32_t i = 0; i < Modern::BUILDING_MAX_PICTURES; i++) {
        const Pixel color = { static_cast<int32_t>(20 + i * 20), 0, static_cast<int32_t>(200 - i * 20) };
        wall.material.pictures[i] = scene.AddImage(color, color);
    }

    for (uint32_t i = 0; i < Modern::BUILDING_MAX_PICTURES; i++) {
        wall.Show(PICTURE, static_cast<float>(i));
        right &= Is(scene.Show(wall), { static_cast<int32_t>(20 + i * 20), 0, static_cast<int32_t>(200 - i * 20) });
    }

    Expect(right, "each of nine pictures is where its programs look for it");
    wall.material.pictures.fill(Modern::BUILDING_NO_PICTURE);
    wall.Show(PICTURE, 0.0f);
    const bool mirror = Is(scene.Show(wall), { 0, 0, 0, 0 });
    wall.Show(PICTURE, 2.0f);
    const bool layer = Is(scene.Show(wall), { 128, 128, 128, 0 });
    scene.m_picture.frame.frame.light.linear = true;
    Expect(mirror && layer && Is(scene.Show(wall), { 186, 186, 186, 0 }), "a layer that is missing is grey, by the way the light is added, and what is added is black");
    scene.m_picture.frame.frame.light.linear = false;
    wall.Show(VOLUME);
    Expect(Is(scene.Show(wall), { 0, 0, 0 }), "the picture of three dimensions is black");
    wall.Show(LAMPS);
    Expect(Is(scene.Show(wall), { 0, 0, 0 }), "the lists of the lamps are there, to their last number, and empty");

    // From the left to the right the picture is there twice: red, then green.
    wall.material.pictures[0] = scene.AddImage({ 255, 0, 0 }, { 0, 255, 0 });
    wall.material.pictures[1] = wall.material.pictures[0];
    wall.material.shader = 0;
    wall.Show(PICTURE, 0.0f);
    const auto second = [&](bool u, bool v) {
        wall.material.clampU = u;
        wall.material.clampV = v;
        return scene.Show(wall, SIDE * 5 / 8, SIDE / 2);
    };
    // Clamped, all of the second half has the last color.
    Expect(Is(second(false, false), { 255, 0, 0 }) && Is(second(false, true), { 255, 0, 0 }) && Is(second(true, false), { 0, 255, 0 }) && Is(second(true, true), { 0, 255, 0 }), "a material repeats, or is clamped along each axis");
}

/// A view along z with an angle of 90 degrees both ways.
void SetPerspective(Modern::Frame& frame) {
    frame.viewToClip = {};
    frame.viewToClip.m[10] = 1.0f;
    frame.viewToClip.m[11] = 1.0f;
    frame.viewToClip.m[14] = -0.1f;
    frame.viewToClip.m[15] = 0.0f;
}

void CheckLampCells() {
    constexpr Modern::BuildingCells CELLS;
    std::vector<uint32_t> lists(LampCellWords(CELLS), 7);
    Modern::Frame frame;
    SetPerspective(frame);
    // A turn, a place, and an eye that does not look through the middle of the screen.
    const float turn = 0.7f;
    frame.groundToView.m = { std::cos(turn), 0.0f, std::sin(turn), 0.0f, -std::sin(turn), 0.0f, std::cos(turn), 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 3.0f, -2.0f, 1.0f, 1.0f };
    frame.viewToClip.m[0] = 1.2f;
    frame.viewToClip.m[5] = 2.1f;
    frame.viewToClip.m[8] = 0.1f;
    auto next = [state = 1u]() mutable {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / static_cast<float>(1 << 24);
    };
    std::vector<Modern::BuildingLamp> lamps(20);

    for (Modern::BuildingLamp& lamp : lamps) {
        lamp.place = { next() * 120.0f - 60.0f, next() * 120.0f - 60.0f, next() * 20.0f - 10.0f };
        lamp.end = 1.0f + next() * 20.0f;
    }

    // One around the eye.
    lamps[0].place = { -3.0f * std::cos(turn) - std::sin(turn), 3.0f * std::sin(turn) - std::cos(turn), 2.0f };
    const LampSlices slices = FillLampCells(frame, CELLS, lamps, lists);
    const auto& view = frame.groundToView.m;
    uint32_t reached = 0;
    uint32_t missed = 0;
    uint32_t listed = 0;
    uint32_t leftOut = 0;
    const auto comes = [&](const Modern::BuildingLamp& lamp) { return ReachesView(frame, lamp); };
    const auto coming = std::ranges::count_if(lamps, comes);

    for (uint32_t i = 0; i < 400000; i++) {
        const float column = next();
        const float row = next();
        const float z = std::exp(next() * std::log(8000.0f)) * 0.1f;
        const float x = (column * 2.0f - 1.0f - frame.viewToClip.m[8]) / frame.viewToClip.m[0] * z;
        const float y = (row * 2.0f - 1.0f) / frame.viewToClip.m[5] * z;
        const uint32_t slice = z <= CELLS.nearest ? 0 : static_cast<uint32_t>(static_cast<float>(CELLS.slices) * std::log(z / CELLS.nearest) / std::log(CELLS.farthest / CELLS.nearest));

        if (slice >= CELLS.slices) {
            continue;
        }

        const uint32_t cell = static_cast<uint32_t>(column * static_cast<float>(CELLS.across)) + CELLS.across * (static_cast<uint32_t>(row * static_cast<float>(CELLS.down)) + CELLS.down * slice);
        const uint32_t* const list = &lists[static_cast<size_t>(cell) * Modern::BUILDING_CELL_WORDS];

        for (uint32_t number = 0; number < lamps.size(); number++) {
            const Modern::Vector3& place = lamps[number].place;
            const auto along = [&](uint32_t axis) { return place.x * view[axis] + place.y * view[4 + axis] + place.z * view[8 + axis] + view[12 + axis]; };
            const float away = std::sqrt((along(0) - x) * (along(0) - x) + (along(1) - y) * (along(1) - y) + (along(2) - z) * (along(2) - z));
            const bool isListed = std::find(list + 1, list + 1 + list[0], number) != list + 1 + list[0];
            reached += away < lamps[number].end * 0.999f;
            leftOut += away < lamps[number].end * 0.999f && !comes(lamps[number]);
            missed += away < lamps[number].end * 0.999f && !isListed;
            missed += isListed && (slice < slices.first || slice >= slices.last);
            listed += isListed;
        }
    }

    printf("  %u places in reach of a lamp, %u in a cell that names one\n", reached, listed);
    Expect(reached > 1000 && !missed && listed < reached * 3, "a cell names each lamp that reaches a place of it, and few others");
    Expect(!leftOut && coming > 0 && coming < std::ssize(lamps), "a lamp that lights a place in view comes into the view, and some of them do not");

    // More than a cell holds.
    lamps = std::vector<Modern::BuildingLamp>(40, lamps[0]);
    FillLampCells(frame, CELLS, lamps, lists);
    bool first = lists[0] == Modern::BUILDING_LAMPS_IN_A_CELL;

    for (uint32_t i = 0; i < Modern::BUILDING_LAMPS_IN_A_CELL; i++) {
        first &= lists[i + 1] == i;
    }

    lamps.assign(1, {});
    lamps[0].place = { 0.0f, 0.0f, 5000.0f };
    const LampSlices none = FillLampCells(frame, CELLS, lamps, lists);
    Expect(first && none.first == none.last && !lists[0], "a cell with too many has the first ones, and lamps out of sight are in none");
}

void CheckLamps(Test& test, const Files& files) {
    Scene scene(test, MakePrograms(files));
    Wall& wall = scene.AddWall();
    SetPerspective(scene.m_picture.frame.frame);
    scene.m_picture.frame.frame.groundToView.m[14] = 1.0f;
    wall.Show(LAMPS);
    std::array<Modern::BuildingLamp, 2> lamps;
    lamps[0].start = 1.0f;
    lamps[1].start = 2.0f;
    lamps[0].end = lamps[1].end = 4.0f;
    const bool none = Is(scene.Show(wall), { 0, 0, 0 });
    scene.m_picture.lamps = lamps;
    const bool two = Is(scene.Show(wall), { 64, 64, 0 });
    scene.m_picture.lamps = std::span(lamps).first(1);
    const bool one = Is(scene.Show(wall), { 32, 32, 0 });
    // Far from the first cell, and then beside it again.
    lamps[0].place = { 0.0f, 0.0f, 100.0f };
    const bool distant = Is(scene.Show(wall), { 0, 32, 0 });
    lamps[0].place = {};
    Expect(none && two && one && distant && Is(scene.Show(wall), { 32, 32, 0 }), "the lamps of a picture are in its lists, and those of the last one are gone");
}

/** Maps of the sun as the client draws them, a square ground each. */
class Maps {
    public:
    static constexpr std::array<float, SunMapsView::MOST> RADII = { 1.0f, 2.0f, 8.0f, 32.0f };

    struct Box {
        VkRect2D area;
        float depth;
    };

    explicit Maps(Test& test) : m_test(test) {
        for (uint32_t i = 0; i < SunMapsView::MOST; i++) {
            ImageDesc desc;
            desc.format = test.context.m_depthFormat;
            desc.width = desc.height = SIDE;
            desc.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            this->m_images[i] = test.context.CreateImage(desc);
            this->view.images[i] = &this->m_images[i];
            this->view.slots[i] = test.bindless.AddImage(this->m_images[i].view);
            Modern::Matrix& to = this->view.toMap[i];
            to.m[0] = 1.0f / RADII[i];
            to.m[5] = -1.0f / RADII[i];
            to.m[10] = 0.1f / RADII[i];
            to.m[14] = 0.5f;
            this->Fill(i, {});
        }

        this->view.count = SunMapsView::MOST;
    }

    ~Maps() {
        this->m_test.frames.Finish();

        for (uint32_t i = 0; i < SunMapsView::MOST; i++) {
            this->m_test.bindless.RemoveImage(this->view.slots[i]);
            this->m_test.context.DestroyImage(this->m_images[i]);
        }
    }

    Maps(const Maps&) = delete;
    Maps& operator=(const Maps&) = delete;

    void Fill(uint32_t map, std::span<const Box> boxes) {
        const VkCommandBuffer commands = this->m_test.frames.Commands();
        Image& image = this->m_images[map];
        Transition(commands, image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depth.imageView = image.targetViews[0];
        depth.imageLayout = image.layout;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = { 1.0f, 0 };
        VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea = { { 0, 0 }, { SIDE, SIDE } };
        rendering.layerCount = 1;
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(commands, &rendering);

        for (const Box& box : boxes) {
            VkClearAttachment clear = {};
            clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            clear.clearValue.depthStencil = { box.depth, 0 };
            const VkClearRect rect = { box.area, 0, 1 };
            vkCmdClearAttachments(commands, 1, &clear, 1, &rect);
        }

        vkCmdEndRendering(commands);
        Transition(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }

    SunMapsView view;

    private:
    Test& m_test;
    std::array<Image, SunMapsView::MOST> m_images;
};

/// Frames without a picture. @return whether the memory of the last one went, and not before its time
bool GivesMemoryBack(Scene& scene) {
    const Clock::time_point now = Clock::now();
    // The first one still sees the last picture.
    scene.m_buildings.Update(now);
    scene.m_buildings.Update(now);
    scene.m_buildings.Update(now + std::chrono::seconds(9));
    const Buildings::Use kept = scene.m_buildings.InUse();
    const VkDeviceSize maps = scene.m_buildings.Sun().Bytes();
    scene.m_buildings.Update(now + std::chrono::seconds(10));
    const Buildings::Use left = scene.m_buildings.InUse();
    printf("  %.1f MB, %.1f of them the maps of the sun; %u bytes after 10 seconds\n", static_cast<double>(kept.bytes) / (1 << 20), static_cast<double>(maps) / (1 << 20), static_cast<uint32_t>(left.bytes));
    // What stands for the lists vertices do not have stays.
    constexpr VkDeviceSize LITTLE = 1024;
    return kept.bytes > LITTLE && maps && left.bytes < LITTLE && !left.items && !scene.m_buildings.Sun().Bytes();
}

void CheckNoFiles(Test& test, const Bytes& vertex) {
    const uint32_t lines = s_logLines;
    Maps maps(test);

    // No file, one of the two, and one that is no program at all.
    for (const Files& files : { Files(), Files{ { TranslatedPrograms::FileName("uber", Stage::Vertex), vertex } }, Files{ { TranslatedPrograms::FileName("uber", Stage::Vertex), vertex }, { TranslatedPrograms::FileName("uber", Stage::Pixel), Bytes(100) } } }) {
        Scene scene(test, MakePrograms(files));
        Wall* const walls[] = { &scene.AddWall() };
        scene.m_picture.ways.shadowMaps = true;
        scene.m_picture.sun = maps.view;
        const Clock::time_point start = Clock::now();
        // They may be known to be missing in the first frame already.
        bool hadMemory = false;

        while (scene.m_buildings.LeftOut().refused != 1 && MillisecondsSince(start) < 20000.0) {
            scene.Prepare(walls);
            hadMemory |= scene.m_buildings.Sun().Bytes() != 0;
            test.frames.Submit();
        }

        scene.Prepare(walls);
        test.frames.Submit();
        const bool hasNone = hadMemory ? GivesMemoryBack(scene) : !scene.m_buildings.InUse().bytes;
        // One picture now and then asks again.
        scene.Prepare(walls);
        test.frames.Submit();

        if (!hasNone || scene.m_buildings.Sun().Bytes()) {
            Expect(false, "without the player's files the buildings keep no memory");
            return;
        }

        if (scene.m_buildings.LeftOut().refused != 1 || scene.m_buildings.CanDraw(0)) {
            Expect(false, "without the player's files every wall is left to the caller, and nothing is said");
            return;
        }
    }

    Expect(s_logLines == lines, "without the player's files every wall is left to the caller, and nothing is said");
    Expect(true, "without the player's files the buildings keep no memory");
}

void CheckSunMaps(Test& test, const Files& files) {
    const uint32_t lines = s_logLines;
    Maps maps(test);
    Scene scene(test, MakePrograms(files));
    Wall& wall = scene.AddWall();
    const auto layer = [&](uint32_t number, uint32_t x, uint32_t y) {
        wall.Show(SUN, static_cast<float>(number));
        return scene.Show(wall, x, y).red;
    };
    const auto isNear = [](int32_t value, int32_t wanted) {
        if (std::abs(value - wanted) > 1) {
            printf("  %d, not %d\n", value, wanted);
        }

        return std::abs(value - wanted) <= 1;
    };
    scene.m_picture.ways.shadowMaps = true;
    maps.Fill(0, std::array{ Maps::Box{ { { 16, 16 }, { 16, 16 } }, 0.25f } });
    maps.Fill(1, std::array{ Maps::Box{ { { 48, 48 }, { 8, 8 } }, 0.6f }, Maps::Box{ { { 36, 36 }, { 4, 4 } }, 0.6f } });
    maps.Fill(3, std::array{ Maps::Box{ { { 0, 0 }, { SIDE, SIDE } }, 0.3f } });
    scene.m_picture.sun = maps.view;
    layer(0, 0, 0);
    // The programs that join the maps are made by a thread.
    const Clock::time_point start = Clock::now();

    while (!scene.m_buildings.Sun().Shadows(scene.m_picture.frame.frame).count && MillisecondsSince(start) < 20000.0) {
        layer(0, 0, 0);
    }

    const bool own = isNear(layer(0, 20, 20), 64) && isNear(layer(0, 40, 20), 255) && isNear(layer(0, 42, 42), 255) && isNear(layer(1, 50, 50), 153) && isNear(layer(1, 38, 38), 153) && isNear(layer(3, 10, 32), 77);
    // A quarter of the first map is there at half the size, at the depth it has there.
    const bool others = isNear(layer(1, 24, 24), 96) && isNear(layer(1, 31, 31), 96) && isNear(layer(1, 23, 24), 255) && isNear(layer(1, 24, 32), 255) && isNear(layer(2, 37, 37), 134) && isNear(layer(2, 30, 30), 120);
    Expect(own && others && s_logLines == lines, "each map of the sun has what those before it hold, where they hold it and as deep");
    Expect(isNear(layer(3, 0, 32), 255) && isNear(layer(3, SIDE - 1, 5), 255) && isNear(layer(3, 7, 0), 255) && isNear(layer(3, 1, SIDE - 1), 255), "past the last one nothing is in the shadow");

    const uint64_t texels = scene.m_buildings.Sun().Texels();
    layer(1, 24, 24);
    const bool still = scene.m_buildings.Sun().Texels() == texels;
    maps.Fill(0, std::array{ Maps::Box{ { { 0, 0 }, { 4, 4 } }, 0.25f } });
    const bool moved = isNear(layer(1, 24, 24), 255) && isNear(layer(1, 17, 17), 96) && isNear(layer(1, 50, 50), 153) && isNear(layer(2, 30, 30), 255) && isNear(layer(2, 37, 37), 134);
    const uint64_t drawn = scene.m_buildings.Sun().Texels() - texels;
    printf("  %.2f maps were copied or drawn for a change in the first\n", static_cast<double>(drawn) / (SIDE * SIDE));
    Expect(still && moved && drawn < SIDE * SIDE * 2, "a map is made again where one of them was drawn, and only then");

    scene.m_picture.sun.isFirstForMoving = true;
    maps.Fill(0, {});
    Expect(isNear(layer(0, 42, 42), 178) && isNear(layer(0, 30, 42), 255), "a first map for what moves alone has what the second one holds");
    scene.m_picture.sun.count = 1;
    maps.Fill(0, std::array{ Maps::Box{ { { 0, 0 }, { SIDE, SIDE } }, 0.25f } });
    Expect(isNear(layer(0, 32, 32), 64) && isNear(layer(0, 0, 32), 255), "one map alone is there too");

    Expect(GivesMemoryBack(scene) && isNear(layer(0, 32, 32), 64), "the memory goes some seconds after the last picture, and comes back with the next one");

    // The camera looks along the light, one yard before the ground.
    Modern::Frame& frame = scene.m_picture.frame.frame;
    SetPerspective(frame);
    scene.m_picture.sun = maps.view;
    scene.Prepare(std::array{ &wall });
    const Modern::BuildingShadows shadows = scene.m_buildings.Sun().Shadows(frame);
    bool farthest = shadows.count == 4;

    for (uint32_t i = 0; i < shadows.count; i++) {
        // The angle has as many yards aside as ahead.
        farthest &= std::abs(shadows.maps[i].farthest - Maps::RADII[i]) < Maps::RADII[i] * 0.11f && shadows.maps[i].farthest < Maps::RADII[i];
    }

    test.frames.Submit();
    Expect(farthest, "a map is read as far as all of the view is in it");
}

void CheckBlends(Test& test, const Files& files) {
    Scene scene(test, MakePrograms(files));
    Wall& wall = scene.AddWall();
    wall.Show(TINT, 1.0f, 0.5f);
    const bool opaque = Is(scene.Show(wall), { 255, 128, 0, 128 });
    wall.material.blend = Modern::BuildingBlend::CutOut;
    const bool cutOut = Is(scene.Show(wall), { 255, 128, 0, 128 });
    wall.material.blend = Modern::BuildingBlend::Blended;
    const bool blended = Is(scene.Show(wall), { 128, 64, 128, 191 }, 2);
    wall.material.blend = Modern::BuildingBlend::Added;
    Expect(opaque && cutOut && blended && Is(scene.Show(wall), { 128, 64, 255, 255 }, 2), "a wall covers what is behind it, is mixed with it, or added to it");
}

void CheckWrites(Test& test, const Files& files) {
    Scene scene(test, MakePrograms(files));
    Wall& first = scene.AddWall();
    Wall& second = scene.AddWall();
    first.Show(TINT, 1.0f, 0.0f);
    second.Show(TINT, 0.0f, 1.0f);
    Wall* const walls[] = { &first, &second };
    scene.Show(walls);
    const uint64_t before = scene.m_buildings.InUse().written;
    scene.m_picture.frame.frame.groundToView.m[12] = 0.25f;
    const bool still = Is(scene.Show(walls), { 0, 255, 0, 128 }) && Is(scene.At(2, SIDE / 2), { 0, 0, 255 });
    const uint64_t moved = scene.m_buildings.InUse().written;
    second.Show(TINT, 1.0f, 1.0f);
    const bool changed = Is(scene.Show(walls), { 255, 255, 0, 128 });
    Expect(before == 2 && still && moved == before && changed && scene.m_buildings.InUse().written == before + 1, "a camera that moves writes no wall again, and a wall that changes is written alone");

    // What glows has a light of its own, which follows the hour.
    second.Show(AMBIENT, 0.0f, 0.5f);
    scene.m_picture.frame.frame.light.skyAmbient = { 0.2f, 0.2f, 0.2f };
    const bool plain = Is(scene.Show(walls), { 51, 51, 51, 128 });
    second.material.glow = { 0.4f, 0.0f, 0.0f };
    const bool glows = Is(scene.Show(walls), { 153, 51, 51, 128 });
    const uint64_t written = scene.m_buildings.InUse().written;
    scene.m_picture.frame.frame.light.skyAmbient = { 0.4f, 0.4f, 0.4f };
    Expect(plain && glows && Is(scene.Show(walls), { 204, 102, 102, 128 }) && scene.m_buildings.InUse().written == written, "a wall that glows adds it to the light of its hour");

    // Two pictures in one submission, the second one another size away.
    second.material.glow = {};
    second.Show(TINT, 0.0f, 1.0f);
    scene.WaitUntilDrawn(walls);
    scene.Draw(2);
    scene.m_picture.frame.frame.groundToView.m[12] = 1.0f;
    first.Show(TINT, 1.0f, 1.0f);
    Wall* const one[] = { &first };
    const bool drawn = scene.Prepare(one) == 1;
    const VkCommandBuffer commands = test.frames.Commands();
    VkRenderingAttachmentInfo color = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = test.color.targetViews[0];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth = color;
    depth.imageView = test.depth.targetViews[0];
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea = { { 0, 0 }, { SIDE, SIDE } };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
    vkCmdBeginRendering(commands, &rendering);
    scene.m_buildings.Begin(commands);
    scene.m_buildings.Draw(commands, 0);
    vkCmdEndRendering(commands);
    test.ReadBack();
    Expect(drawn && Is(scene.At(2, SIDE / 2), { 0, 0, 255 }) && Is(scene.At(SIDE * 3 / 8, SIDE / 2), { 0, 255, 0, 128 }) && Is(scene.At(SIDE * 3 / 4, SIDE / 2), { 255, 255, 0, 128 }),
        "two pictures in a submission each have their own camera and their own walls");
    scene.m_picture.frame.frame.groundToView.m[12] = 0.0f;

    // Many walls: the lists grow, and what is not shown any more gives its room back.
    std::vector<Wall*> many;

    for (uint32_t i = 0; i < 3000; i++) {
        many.push_back(&scene.AddWall());
        many.back()->Show(TINT, static_cast<float>(i % 2), 1.0f);
    }

    const bool all = Is(scene.Show(many), { 255, 255, 0, 128 }) && Is(scene.At(2, 2), { 255, 255, 0, 128 });
    const Buildings::Use most = scene.m_buildings.InUse();

    for (uint64_t i = 0; i < Buildings::KEPT_FOR + 200; i++) {
        scene.Prepare(walls);
        test.frames.Submit();
        scene.m_buildings.Update(Clock::now());
    }

    const bool after = Is(scene.Show(walls), { 0, 255, 0, 128 });
    printf("  %u walls take %.1f MB, 2 after them %u places\n", most.items, static_cast<double>(most.bytes) / (1 << 20), scene.m_buildings.InUse().items);
    Expect(all && most.items >= 3000 && after && scene.m_buildings.InUse().items == 2, "thousands of walls have room, and give it back once they are out of sight");
}

#ifdef WOWDECOMP_DEBUG_FEATURES
void CheckRefused(Test& test, const Files& files) {
    {
        const uint32_t lines = s_logLines;
        Scene scene(test, MakePrograms(files));
        Wall* const walls[] = { &scene.AddWall() };
        _putenv_s("WOW_VK_REFUSE_GROUND", "all");
        const Clock::time_point start = Clock::now();

        while (scene.m_buildings.LeftOut().refused != 1 && MillisecondsSince(start) < 20000.0) {
            scene.Prepare(walls);
            test.frames.Submit();
        }

        _putenv_s("WOW_VK_REFUSE_GROUND", "");
        Expect(scene.m_buildings.LeftOut().refused == 1 && !scene.m_buildings.CanDraw(0) && s_logLines == lines, "a wall whose pipeline the driver refuses is left to the caller, and nothing is said");
    }

    for (const std::string lacking : { "Building black", "Building grey", "Building black volume", "Building constants", "Building pixel records", "Building vertex records", "Building blocks", "Building view", "Building places", "Building lamps",
             "Building lamp cells" }) {
        Scene scene(test, MakePrograms(files));
        Wall& wall = scene.AddWall();
        wall.Show(TINT, 1.0f, 1.0f);
        Wall* const walls[] = { &wall };
        test.context.m_refuses = [&lacking](const char* name) { return name && lacking == name; };
        const bool none = !scene.Prepare(walls) && scene.m_buildings.LeftOut().noRoom == 1 && !scene.m_buildings.CanDraw(0);
        test.frames.Submit();
        test.context.m_refuses = {};

        if (!none || !Is(scene.Show(wall), { 255, 255, 0, 128 })) {
            printf("  without %s\n", lacking.c_str());
            Expect(false, "without memory a wall is left to the caller, and drawn once there is some");
            return;
        }
    }

    Expect(true, "without memory a wall is left to the caller, and drawn once there is some");

    // The lists grow in the middle of a picture, and nothing names the new ones to the programs.
    Scene scene(test, MakePrograms(files));
    std::vector<Wall*> walls;

    for (uint32_t i = 0; i < 3000; i++) {
        walls.push_back(&scene.AddWall());
        walls.back()->Show(TINT, 1.0f, 1.0f);
    }

    const bool one = Is(scene.Show(*walls[0]), { 255, 255, 0, 128 });
    test.context.m_refuses = [](const char* name) { return name && !strcmp(name, "Building lists"); };
    const bool none = !scene.Prepare(walls) && scene.m_buildings.LeftOut().noRoom == walls.size() && !scene.m_buildings.CanDraw(0);
    test.frames.Submit();
    test.context.m_refuses = {};
    Expect(one && none && Is(scene.Show(walls), { 255, 255, 0, 128 }), "nor is any wall of a picture drawn whose lists grew and cannot be read");
}
#endif

/// The programs of the player with a lamp and with a map of the sun.
void CheckFolderLight(Test& test, const Files& files) {
    Maps maps(test);
    Scene scene(test, MakePrograms(files));
    Modern::Frame& frame = scene.m_picture.frame.frame;
    SetPerspective(frame);
    // The wall fills the picture.
    frame.groundToView.m[14] = 1.0f;
    frame.light.skyAmbient = frame.light.horizonAmbient = frame.light.groundAmbient = { 0.2f, 0.2f, 0.2f };
    SamplerDesc sampler;
    sampler.compare = true;
    scene.m_picture.frame.shadowSampler = test.bindless.Sampler(sampler);
    const uint32_t picture = scene.AddImage({ 200, 200, 200 }, { 200, 200, 200 });
    Wall& wall = scene.AddWall();
    wall.material.pictures.fill(picture);
    wall.item.isOutside = true;
    const auto at = [&](uint32_t x) { return scene.Show(wall, x, SIDE / 2).red; };
    const int32_t dark = at(SIDE / 2);
    Modern::BuildingLamp lamp;
    lamp.place = { 0.0f, 0.0f, 0.5f };
    lamp.colour = { 0.5f, 0.5f, 0.5f };
    lamp.end = 1.0f;
    scene.m_picture.lamps = std::span(&lamp, 1);
    const int32_t under = at(SIDE / 2);
    const int32_t beside = scene.At(2, 2).red;
    lamp.end = 3.0f;
    at(SIDE / 2);
    const int32_t wide = scene.At(SIDE / 8, SIDE / 2).red;
    lamp.cone = true;
    lamp.outerAngle = 0.5f;
    const int32_t inside = at(SIDE / 2);
    const int32_t outside = scene.At(SIDE / 8, SIDE / 2).red;
    Expect(wide > dark + 10 && inside > dark + 30 && outside == dark, "a lamp with a cone lights what is in it alone");
    scene.m_picture.quality.localLights = false;
    const int32_t off = at(SIDE / 2);
    printf("  a wall %d, under a lamp %d, beside it %d, without lamps %d\n", dark, under, beside, off);
    Expect(under > dark + 30 && beside == dark && off == dark, "a lamp lights the wall it reaches, and not without lamps in the quality");

    scene.m_picture.quality = {};
    scene.m_picture.lamps = {};
    frame.light.sunDirection = { 0.0f, 0.0f, -1.0f };
    frame.light.sunColour = { 0.4f, 0.4f, 0.4f };
    const int32_t sunny = at(SIDE / 2);
    // The left half of the wall is behind something.
    maps.Fill(1, std::array{ Maps::Box{ { { 0, 0 }, { SIDE / 2, SIDE } }, 0.52f } });
    scene.m_picture.ways.shadowMaps = true;
    scene.m_picture.sun = maps.view;
    const Clock::time_point start = Clock::now();
    maps.view.toMap[1].m[14] = 0.55f;
    scene.m_picture.sun = maps.view;
    at(0);

    while (!scene.m_buildings.Sun().Shadows(frame).count && MillisecondsSince(start) < 20000.0) {
        at(0);
    }

    const int32_t left = at(SIDE / 4);
    const int32_t right = scene.At(SIDE * 3 / 4, SIDE / 2).red;
    scene.m_picture.quality.shadows = false;
    const int32_t without = at(SIDE / 4);
    wall.item.isOutside = false;
    scene.m_picture.quality.shadows = true;
    const int32_t room = at(SIDE / 4);
    printf("  in the sun %d, in the shadow %d and beside it %d, without shadows %d; in a room %d\n", sunny, left, right, without, room);
    // The programs let a twentieth of the sun through at most.
    Expect(sunny > dark + 30 && left >= dark && left < dark + (sunny - dark) / 8 && right == sunny && without == sunny, "what the maps hold keeps the sun from a wall, and not without shadows in the quality");
}

/// The programs of the player with a fog that is a straight line between two distances.
void CheckFolderFog(Test& test, const Files& files) {
    Scene scene(test, MakePrograms(files));
    SetPerspective(scene.m_picture.frame.frame);
    scene.m_picture.frame.frame.groundToView.m[14] = 1.0f;
    Modern::Fog fog;
    fog.older = true;
    fog.start = 0.5f;
    fog.end = 2.0f;
    scene.m_picture.frame.frame.fogs = std::span(&fog, 1);
    Wall& wall = scene.AddWall();
    wall.material.pictures.fill(scene.AddImage({ 200, 200, 200 }, { 200, 200, 200 }));
    wall.material.unlit = true;
    const int32_t middle = scene.Show(wall).red;
    const int32_t corner = scene.At(1, 1).red;
    // The corner is as deep as the middle and farther from the eye: a fog that starts as much nearer is the same in the middle.
    const float aside = 1.0f - 3.0f / static_cast<float>(SIDE);
    const float farther = std::sqrt(1.0f + 2.0f * aside * aside) - 1.0f;
    fog.start -= farther;
    fog.end -= farther;
    const int32_t wanted = scene.Show(wall).red;
    printf("  behind a fog the middle is %d and the corner %d; by its distance from the eye it would be %d, by its depth %d\n", middle, corner, wanted, middle);
    Expect(corner < middle - 20 && std::abs(corner - wanted) <= 1, "the fog of the player's programs is that of the distance from the eye");
}

/// Every program of the player that a building may choose, with a wall of every shader.
void CheckFolder(Test& test, const Files& files) {
    const uint32_t lines = s_logLines;
    Scene scene(test, MakePrograms(files));
    const Modern::Fog fog;
    scene.m_picture.frame.frame.fogs = std::span(&fog, 1);
    scene.m_picture.frame.frame.light.sunDirection = { 0.0f, 0.0f, -1.0f };
    const uint32_t picture = scene.AddImage({ 200, 150, 100 }, { 200, 150, 100 });
    std::vector<Wall*> walls;

    for (uint32_t shader = 0; shader <= 24; shader++) {
        for (Modern::BuildingBlend blend : { Modern::BuildingBlend::Opaque, Modern::BuildingBlend::CutOut, Modern::BuildingBlend::Blended, Modern::BuildingBlend::Added }) {
            if (!Modern::BuildingPictureCount(shader)) {
                continue;
            }

            Wall& wall = scene.AddWall(shader);
            wall.material.pictures.fill(picture);
            wall.material.blend = blend;
            wall.item.firstColours = scene.Colours();
            wall.item.layers = scene.Layers();
            walls.push_back(&wall);
        }
    }

    bool allDrawn = true;
    uint32_t dark = 0;
    double longest = 0.0;
    double worst = 0.0;

    for (const Modern::BuildingQuality& quality : Qualities()) {
        scene.m_picture.quality = quality;
        allDrawn &= scene.WaitUntilDrawn(walls);
        longest = std::max(longest, scene.m_waited);
        worst = std::max(worst, scene.m_worst);
        scene.Draw(static_cast<uint32_t>(walls.size()));
        test.frames.Submit();

        // One by one at the highest and at the lowest quality: the first of them is opaque.
        for (size_t i = 0; i < walls.size() && (quality == Modern::BuildingQuality() || quality == Qualities().front()); i += 4) {
            const Pixel pixel = scene.Show(*walls[i]);
            const bool isDark = pixel.red + pixel.green + pixel.blue < 60 || (pixel.blue == 255 && !pixel.red);
            dark += isDark;

            if (isDark || pixel.alpha != 255) {
                printf("  shader %u: %d %d %d %d\n", walls[i]->material.shader, pixel.red, pixel.green, pixel.blue, pixel.alpha);
            }
        }
    }

    printf("  %zu walls at %zu qualities; the longest wait for the programs of one %.0f ms, the longest Prepare %.2f ms\n", walls.size(), Qualities().size(), longest, worst);
    Expect(allDrawn && !dark && s_logLines == lines, "every shader is drawn by the programs of the player, in every blend and at every quality");
}

} // namespace

void CheckBuildings(Test& test, const char* folder) {
    const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);
    std::string message;
    Bytes vertex;
    Bytes pixel;
    const bool compiled = compiler.Compile(VERTEX, "vs_6_0", vertex, message) && compiler.Compile(PIXEL, "ps_6_0", pixel, message);

    if (!compiled) {
        printf("  %s\n", message.c_str());
    }

    Expect(compiled, "the small programs of the buildings are compiled");

    if (!compiled) {
        return;
    }

    const std::string vertexName = TranslatedPrograms::FileName("uber", Stage::Vertex);
    const std::string pixelName = TranslatedPrograms::FileName("uber", Stage::Pixel);
    const Files files = { { vertexName, MakeFile(Stage::Vertex, vertex) }, { pixelName, MakeFile(Stage::Pixel, pixel) } };
    CheckBegin(test, files);
    CheckNoFiles(test, files.at(vertexName));
    CheckVertices(test, files);
    CheckPictures(test, files);
    CheckLampCells();
    CheckLamps(test, files);
    CheckSunMaps(test, files);
    CheckBlends(test, files);
    CheckWrites(test, files);
#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckRefused(test, files);
#endif

    if (!folder) {
        printf("skipped: the buildings with the programs of a player, without a folder of files on the command line\n");
        return;
    }

    const Files players = { { vertexName, ModernProgramsTest::ReadFile(fs::path(folder) / vertexName) }, { pixelName, ModernProgramsTest::ReadFile(fs::path(folder) / pixelName) } };
    CheckFolderLight(test, players);
    CheckFolderFog(test, players);
    CheckFolder(test, players);
}
