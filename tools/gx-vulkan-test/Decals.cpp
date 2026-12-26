// The sheets that are laid on what is behind them (Models.h, modern-programs/Decal.h). The ground is a picture of the depth: flat, and seen
// from above by an eye that is inside of the box around the sheet. With small programs that show where on the sheet a pixel is; with the folder of a
// player's files on the command line by these too.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <thread>
#include <vector>
#include "engine/graphics/device/ModelRenderer.h"
#include "engine/graphics/device/modern-programs/Decal.h"
#include "engine/graphics/device/vulkan/Models.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/vulkan/ViewportRect.h"
#include "engine/math/C44Matrix.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;
using ModernProgramsTest::Bytes;
using Files = std::map<std::string, Bytes>;

constexpr uint32_t SIDE = 96;
/// How high the eye is over the ground: less than the box reaches.
constexpr float EYE = Modern::DECAL_REACH * 0.75f;
constexpr float NEAR_CLIP = 0.1f;
/// Half the side of the sheet, so that it covers two thirds of the picture across and down.
constexpr float HALF = 1.0f;

const char* const VERTEX = R"(
cbuffer Box : register(b0) { float4 before[9]; float4 size; float4 between[2]; float4 toView[3]; };
cbuffer Projection : register(b4) { float4 toClip[4]; };
struct In { float3 place : P0; float3 normal : P1; };
struct Out { float4 position : SV_Position; float3 view : A; };
Out main(In input) {
    float4 place = float4(input.place * size.xyz, 1);
    float4 view = float4(dot(toView[0], place), dot(toView[1], place), dot(toView[2], place), 1);
    Out result;
    result.position = float4(dot(toClip[0], view), dot(toClip[1], view), dot(toClip[2], view), dot(toClip[3], view));
    result.view = view.xyz;
    return result;
}
)";

/// Red and green are the coordinates of the place on the sheet.
const char* const PIXEL = R"(
cbuffer Sheet : register(b1) { float4 toBox[3]; float4 before[4]; float4 sizes; float4 between[14]; float4 toCoordinates[2]; };
Texture2D depth : register(t10);
struct In { float4 position : SV_Position; float3 view : A; };
float4 main(In input) : SV_Target {
    float4 place = float4(input.view * (depth.Load(int3(input.position.xy, 0)).r / input.view.z), 1);
    float3 box = float3(dot(toBox[0], place), dot(toBox[1], place), dot(toBox[2], place)) * sizes.yzw;
    clip(0.5 - max(max(abs(box.x), abs(box.y)), abs(box.z)));
    return float4(dot(toCoordinates[0], place), dot(toCoordinates[1], place), 0, 1);
}
)";

struct Colour {
    int32_t red;
    int32_t green;
    int32_t blue;
};

/** The ground, the eye over it, and one sheet. */
class Floor {
    public:
    Floor(Test& test, const Files& files) : m_test(test) {
        test.MakeTargets(SIDE, SIDE);
        this->m_models.Create(test.context, test.frames, test.bindless, test.pipelines, std::make_shared<TranslatedPrograms>([files](const std::string& name, size_t most, std::vector<std::byte>& bytes) {
            const auto found = files.find(name);
            bytes = found != files.end() && found->second.size() <= most ? found->second : Bytes();
            return !bytes.empty();
        }, std::string()));
        this->MakeGround();
        this->MakeScene();

        for (uint32_t i = 0; i < this->m_sheet.size(); i++) {
            const float u = i & 1 ? 1.0f : 0.0f;
            const float v = i & 2 ? 1.0f : 0.0f;
            this->m_sheet[i] = { { (u * 2.0f - 1.0f) * HALF, (v * 2.0f - 1.0f) * HALF, 0.0f }, { 0.0f, 0.0f, 1.0f }, { Modern::Vector2{ u, v }, Modern::Vector2{ u, v } } };
        }

        this->m_hasShape = Modern::MakeDecalShape(this->m_sheet, this->m_shape);
        this->m_material.textureCount = 1;
        this->m_material.unlit = true;
        this->m_material.pictures.fill(Modern::MODEL_NO_PICTURE);
        this->m_place.bonesToView = true;
        this->m_run.copyCount = 1;
        this->m_item.decal = &this->m_shape;
        this->m_pass.scene = &this->m_scene;
        this->m_pass.materials = { &this->m_material, 1 };
        this->m_pass.states = { &this->m_state, 1 };
        this->m_pass.places = { &this->m_place, 1 };
        this->m_pass.runs = { &this->m_run, 1 };
        this->m_pass.viewDepth = this->m_groundSlot;
        this->m_pass.nearestSampler = this->m_scene.frame.nearestSampler;
        this->m_pass.normals = Bindless::BLACK_SLOT;
    }

    ~Floor() {
        this->m_test.frames.Finish();
        this->m_models.Destroy();
        this->m_test.bindless.RemoveImage(this->m_groundSlot);
        this->m_test.context.DestroyImage(this->m_ground);
        vkDestroyBufferView(this->m_test.context.m_device, this->m_scene.lampCells, nullptr);
        this->m_test.context.DestroyBuffer(this->m_blocks);
        this->m_test.context.DestroyBuffer(this->m_cells);
    }

    Floor(const Floor&) = delete;
    Floor& operator=(const Floor&) = delete;

    /**
     * Draws the sheet with its model scaled along its three axes, a mirror below 0.
     *
     * @return whether it was drawn
     */
    bool Lay(float x, float y, float z) {
        // From above: what is to the right and what is ahead stay, and the height is how far it is below the eye.
        constexpr float OF_THE_VIEW = -1.0f;
        const C44Matrix bone(x, 0.0f, 0.0f, 0.0f, 0.0f, y, 0.0f, 0.0f, 0.0f, 0.0f, OF_THE_VIEW * z, 0.0f, 0.0f, 0.0f, EYE, 1.0f);
        const C44Matrix* const bones[] = { &bone };
        this->m_pass.bones = bones;
        const TargetFormats targets = { this->m_test.desc.colorFormat, this->m_test.desc.depthFormat, this->m_test.depth.samples };
        bool isReady = false;

        // 20 seconds at most.
        for (uint32_t i = 0; i < 20000 && !isReady; i++) {
            this->m_models.Prepare(this->m_pass, targets, { &this->m_item, 1 });
            isReady = !this->m_models.LeftOut().loading;

            if (!isReady) {
                this->m_test.frames.Submit();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        const bool isDrawn = this->m_models.CanDraw(0);
        const VkCommandBuffer commands = this->m_test.BeginPass();
        constexpr float WHOLE = static_cast<float>(SIDE);
        // As every draw of the client: up is up, and half a pixel off.
        const VkViewport viewport = { ViewportRect::HALF_PIXEL, WHOLE + ViewportRect::HALF_PIXEL, WHOLE, -WHOLE, 0.0f, 1.0f };
        vkCmdSetViewport(commands, 0, 1, &viewport);
        vkCmdSetDepthTestEnable(commands, VK_FALSE);
        vkCmdSetDepthWriteEnable(commands, VK_FALSE);
        vkCmdSetCullMode(commands, CullingOfDecal(x * y * z * OF_THE_VIEW, OF_THE_VIEW) == 1 ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT);
        this->m_test.bindless.Bind(commands);

        if (isDrawn) {
            this->m_models.Begin(commands);
            this->m_models.Draw(commands, 0);
        }

        vkCmdEndRendering(commands);
        this->m_pass.bones = {};
        this->m_test.ReadBack();
        return isDrawn;
    }

    /// @param x  where on the ground, to the right and ahead of what is under the eye
    Colour At(float x, float y) const {
        const auto pixel = [](float along) { return static_cast<uint32_t>((along / EYE * 0.5f + 0.5f) * static_cast<float>(SIDE)); };
        const uint8_t* const texel = this->m_test.Pixel(pixel(x), pixel(-y));
        return { texel[2], texel[1], texel[0] };
    }

    Models m_models;
    std::array<Modern::DecalVertex, 4> m_sheet;
    bool m_hasShape = false;

    private:
    void MakeGround() {
        ImageDesc desc;
        desc.format = VK_FORMAT_R32_SFLOAT;
        desc.width = desc.height = SIDE;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        this->m_ground = this->m_test.context.CreateImage(desc);
        this->m_groundSlot = this->m_test.bindless.AddImage(this->m_ground.view);
        const std::vector<float> depths(SIDE * SIDE, EYE);
        const Slice slice = this->m_test.frames.Upload(depths.size() * sizeof(float), 16);
        memcpy(slice.data, depths.data(), depths.size() * sizeof(float));
        const VkCommandBuffer uploads = this->m_test.frames.Uploads();
        VkBufferImageCopy region = {};
        region.bufferOffset = slice.offset;
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { SIDE, SIDE, 1 };
        Transition(uploads, this->m_ground, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdCopyBufferToImage(uploads, slice.buffer, this->m_ground.handle, this->m_ground.layout, 1, &region);
        Transition(uploads, this->m_ground, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }

    /// What the buildings give the models: here one memory of zeros, but for the way to the clip space.
    void MakeScene() {
        constexpr VkDeviceSize ZEROS = 65536;
        constexpr VkDeviceSize CELLS = 256;
        Context& context = this->m_test.context;
        this->m_blocks = context.CreateBuffer(ZEROS + Modern::PROJECTION_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, BufferMemory::Upload, "Zeros");
        this->m_cells = context.CreateBuffer(CELLS, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT, BufferMemory::Upload, "No lamps");
        memset(this->m_blocks.mapped, 0, ZEROS);
        memset(this->m_cells.mapped, 0, CELLS);
        VkBufferViewCreateInfo view = { VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO };
        view.buffer = this->m_cells.handle;
        view.format = VK_FORMAT_R16_UINT;
        view.range = VK_WHOLE_SIZE;
        vkCreateBufferView(context.m_device, &view, nullptr, &this->m_scene.lampCells);
        SamplerDesc sampler;
        sampler.mag = sampler.min = VK_FILTER_NEAREST;
        Modern::SceneFrame& frame = this->m_scene.frame;
        frame.frame.layerSampler = frame.frame.clampSampler = frame.clampUSampler = frame.clampVSampler = frame.clampBothSampler = frame.nearestSampler = this->m_test.bindless.Sampler(sampler);
        frame.frame.width = frame.frame.height = SIDE;
        frame.black = frame.frame.shadowMask = frame.frame.light0 = frame.frame.light1 = frame.frame.fogGrid = Bindless::BLACK_SLOT;
        // The edges of the picture are as far to the side as the place is along the view.
        frame.frame.viewToClip = {};
        frame.frame.viewToClip.m[10] = frame.frame.viewToClip.m[11] = 1.0f;
        frame.frame.viewToClip.m[14] = -NEAR_CLIP;
        frame.frame.viewToClip.m[15] = 0.0f;
        this->m_scene.ways = { Modern::LightSource::Cells, true };
        this->m_scene.unread = this->m_scene.extraLight = this->m_scene.light = this->m_scene.screen = this->m_scene.cells = this->m_scene.shadows = this->m_blocks.address;
        this->m_scene.projection = this->m_blocks.address + ZEROS;
        this->m_scene.lamps = this->m_blocks.handle;
        std::array<std::byte, Modern::PROJECTION_BYTES> projection;
        Modern::FillProjection(frame, projection);
        memcpy(this->m_blocks.mapped + ZEROS, projection.data(), projection.size());
    }

    Test& m_test;
    Image m_ground;
    uint32_t m_groundSlot = 0;
    Buffer m_blocks;
    Buffer m_cells;
    SceneOfPicture m_scene;
    Modern::DecalShape m_shape;
    Modern::ModelMaterial m_material;
    Modern::ModelState m_state;
    Modern::ModelPlacement m_place;
    ModelRun m_run;
    ModelItem m_item;
    ModelPass m_pass;
};

bool IsClear(const Colour& colour) {
    return !colour.red && !colour.green && colour.blue == 255;
}

/// Whether the ground under the sheet has another colour than before, right to its edges, and the rest has not.
bool IsCovered(const Floor& floor) {
    constexpr float INSIDE = HALF * 0.9f;
    constexpr float OUTSIDE = HALF * 1.1f;
    bool isRight = !IsClear(floor.At(0.0f, 0.0f));

    for (const auto& [x, y] : { std::pair{ 1.0f, 1.0f }, std::pair{ -1.0f, 1.0f }, std::pair{ 1.0f, -1.0f }, std::pair{ -1.0f, -1.0f } }) {
        isRight &= !IsClear(floor.At(x * INSIDE, y * INSIDE)) && IsClear(floor.At(x * OUTSIDE, 0.0f)) && IsClear(floor.At(0.0f, y * OUTSIDE));
    }

    return isRight;
}

/// Whether the point of the sheet at a place of the ground is the one with these coordinates.
bool Shows(const Floor& floor, float x, float y, float u, float v) {
    const Colour colour = floor.At(x, y);
    // A pixel is a 64th of the sheet.
    constexpr int32_t APART = 6;
    const bool isRight = std::abs(colour.red - static_cast<int32_t>(u * 255.0f)) <= APART && std::abs(colour.green - static_cast<int32_t>(v * 255.0f)) <= APART && !colour.blue;

    if (!isRight) {
        printf("  at %.2f %.2f the colour is %d %d %d\n", x, y, colour.red, colour.green, colour.blue);
    }

    return isRight;
}

Modern::ProgramPair Programs() {
    Modern::DecalKind kind;
    kind.unlit = true;
    kind.ways = { Modern::LightSource::Cells, true };
    Modern::ProgramPair programs;
    Modern::ChooseDecalPrograms(kind, programs);
    return programs;
}

} // namespace

void CheckDecals(Test& test, const char* folder) {
    const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);
    const Modern::ProgramPair names = Programs();
    Bytes vertex;
    Bytes pixel;
    std::string message;
    const bool isMade = compiler.Compile(VERTEX, "vs_6_0", vertex, message) && compiler.Compile(PIXEL, "ps_6_0", pixel, message);
    Expect(isMade, "the small programs of a sheet are compiled");

    if (!isMade) {
        printf("  %s\n", message.c_str());
        return;
    }

    const std::vector<uint32_t> entries(64, 0);
    Files files;
    files[TranslatedPrograms::FileName(names.vertex.container, names.vertex.stage)] = ModernProgramsTest::MakeContainer({ vertex }, entries);
    files[TranslatedPrograms::FileName(names.pixel.container, names.pixel.stage)] = ModernProgramsTest::MakeContainer({ pixel }, entries);

    {
        Floor floor(test, files);
        Expect(floor.m_hasShape && floor.Lay(1.0f, 1.0f, 1.0f) && IsCovered(floor), "a sheet is laid on the ground, seen from inside of its box, and on nothing beside it");
        Expect(Shows(floor, 0.5f, -0.75f, 0.75f, 0.125f), "with the point of the sheet that is over it");
        Expect(floor.Lay(-1.0f, 1.0f, 1.0f) && IsCovered(floor) && Shows(floor, 0.5f, -0.75f, 0.25f, 0.125f), "one of a model that is mirrored is there as well, turned over");
        const bool isLaid = floor.Lay(0.0f, 0.0f, 0.0f);
        Expect(!isLaid && floor.m_models.LeftOut().noRoom == 1 && IsClear(floor.At(0.0f, 0.0f)), "one of a model without a size is left out");
        Expect(floor.Lay(1.0f, 1.0f, 1.0f) && IsCovered(floor), "and is back with a size");
    }

    if (folder) {
        for (auto& [name, bytes] : files) {
            bytes = ModernProgramsTest::ReadFile(std::filesystem::path(folder) / name);
        }

        Floor floor(test, files);
        Expect(floor.Lay(1.0f, 1.0f, 1.0f) && IsCovered(floor), "the programs of the player's files lay it on the same place");
        Expect(floor.Lay(-1.0f, 1.0f, 1.0f) && IsCovered(floor), "and that of a mirrored model");
    }
}
