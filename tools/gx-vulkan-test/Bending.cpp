// The particles that bend what is behind them (BendingPass.h). The checks work on files made here, with small programs that do the two steps
// in short; with the folder of a player's files on the command line these do them too.
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <thread>
#include <vector>
#include "engine/graphics/device/modern-programs/Bending.h"
#include "engine/graphics/device/vulkan/BendingPass.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;
using ModernProgramsTest::Bytes;
using Files = std::map<std::string, Bytes>;
using Pixels = std::vector<uint32_t>;

constexpr uint32_t SIDE = 128;
constexpr uint32_t TEXTURE_SIDE = 64;
/// How far along the view the particle is, and what is behind it and before it.
constexpr float PARTICLE_AWAY = 10.0f;
constexpr float BEHIND = 90.0f;
constexpr float BEFORE = 5.0f;
constexpr float NEAR_CLIP = 0.1f;
/// The particle covers the pixels from the first to the last, across and down.
constexpr uint32_t FIRST = SIDE / 4;
constexpr uint32_t LAST = SIDE - SIDE / 4;
/// How far a drop moves what is behind it, at the mean and at least, in pixels: the programs made here, and those of a player, which move it by a
/// share of the picture, and this one is small.
constexpr double OF_THESE = 0.25;
constexpr double OF_THE_PLAYERS = 0.03;

const char* const HEIGHTS_VERTEX = R"(
cbuffer Projection : register(b4) { float4 toClip[4]; };
struct In { float3 place : P0; float4 colour : P1; float2 first : P2; float2 second : P3; float2 third : P4; float2 unread : P5; };
struct Out { float4 position : SV_Position; float4 colour : A; float2 texel : B; float away : C; };
Out main(In input) {
    float4 view = float4(input.place, 1);
    Out result;
    result.position = float4(dot(toClip[0], view), dot(toClip[1], view), dot(toClip[2], view), dot(toClip[3], view));
    result.colour = input.colour;
    result.texel = input.first;
    result.away = view.z;
    return result;
}
)";

/// With the distance of what is behind.
const char* const HEIGHTS_SOFT_PIXEL = R"(
cbuffer Screen : register(b6) { float4 screen[2]; };
Texture2D image : register(t0);
Texture2D behind : register(t10);
SamplerState clamps : register(s0);
SamplerState nearest : register(s10);
struct In { float4 position : SV_Position; float4 colour : A; float2 texel : B; float away : C; };
float4 main(In input) : SV_Target {
    float height = image.Sample(clamps, input.texel).r * input.colour.r;
    float away = behind.Sample(nearest, input.position.xy * screen[1].xy).r;
    return float4(height, 0, 0, away > input.away ? input.colour.a : 0);
}
)";

const char* const HEIGHTS_HARD_PIXEL = R"(
Texture2D image : register(t0);
SamplerState clamps : register(s0);
struct In { float4 position : SV_Position; float4 colour : A; float2 texel : B; float away : C; };
float4 main(In input) : SV_Target {
    return float4(image.Sample(clamps, input.texel).r * input.colour.r, 0, 0, input.colour.a);
}
)";

const char* const APPLY_VERTEX = R"(
cbuffer Move : register(b1) { float4 move; };
struct Out { float4 position : SV_Position; float2 texel : A; };
Out main(uint number : SV_VertexID) {
    float2 corner = float2(number == 1 ? 3 : -1, number == 2 ? 3 : -1);
    Out result;
    result.position = float4(corner, 0, 1);
    result.texel = float2(corner.x, -corner.y) * 0.5 + 0.5 + move.zw;
    return result;
}
)";

const char* const APPLY_PIXEL = R"(
cbuffer Bend : register(b1) { float4 stepAndDistance; };
Texture2D scene : register(t0);
Texture2D heights : register(t1);
SamplerState clamps : register(s0);
struct In { float4 position : SV_Position; float2 texel : A; };
float4 main(In input) : SV_Target {
    float2 to = stepAndDistance.xy;
    float left = heights.Sample(clamps, input.texel - float2(to.x, 0)).r;
    float right = heights.Sample(clamps, input.texel + float2(to.x, 0)).r;
    float above = heights.Sample(clamps, input.texel - float2(0, to.y)).r;
    float below = heights.Sample(clamps, input.texel + float2(0, to.y)).r;
    float2 slope = left * right * above * below == 0 ? 0 : float2(right - left, above - below);
    return float4(scene.Sample(clamps, input.texel + slope * stepAndDistance.zw * 4).rgb, 0);
}
)";

/// A file for each program, the same one at every entry but where the particles have hard edges.
bool MakeFiles(Files& files) {
    const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);
    const Modern::BendChoice soft = Modern::ChooseBending({}, {});
    const Modern::BendChoice hard = Modern::ChooseBending({}, { false });
    bool isMade = true;
    const auto make = [&](const Modern::ProgramName& name, const char* profile, const char* source, const char* other = nullptr, uint32_t otherEntry = 0) {
        std::vector<Bytes> programs(other ? 2 : 1);
        std::vector<uint32_t> entries(64, 0);
        std::string message;
        isMade = isMade && compiler.Compile(source, profile, programs[0], message) && (!other || compiler.Compile(other, profile, programs[1], message));

        if (!isMade) {
            printf("  %s\n", message.c_str());
            return;
        }

        if (other) {
            entries[otherEntry] = 1;
        }

        files[TranslatedPrograms::FileName(name.container, name.stage)] = ModernProgramsTest::MakeContainer(programs, entries);
    };
    make(soft.heights.vertex, "vs_6_0", HEIGHTS_VERTEX);
    make(soft.heights.pixel, "ps_6_0", HEIGHTS_SOFT_PIXEL, HEIGHTS_HARD_PIXEL, hard.heights.pixel.entry);
    make(soft.apply.vertex, "vs_6_0", APPLY_VERTEX);
    make(soft.apply.pixel, "ps_6_0", APPLY_PIXEL);
    return isMade;
}

/// A scene whose colours say where they are: blue across, green down.
Pixels Ramp() {
    Pixels pixels(SIDE * SIDE);

    for (uint32_t i = 0; i < pixels.size(); i++) {
        pixels[i] = 0xFF000000 | (i / SIDE * 2) << 8 | (i % SIDE * 2);
    }

    return pixels;
}

/// One where no pixel is as those beside it: a read between two of them shows.
Pixels Noise() {
    Pixels pixels(SIDE * SIDE);
    uint32_t number = 1;

    for (uint32_t& pixel : pixels) {
        number = number * 1664525 + 1013904223;
        pixel = 0xFF000000 | number >> 8;
    }

    return pixels;
}

/// What the particle shows: a drop, or a glass that is flat.
Pixels Form(bool isBump) {
    Pixels texels(TEXTURE_SIDE * TEXTURE_SIDE);

    for (uint32_t i = 0; i < texels.size(); i++) {
        constexpr float MIDDLE = TEXTURE_SIDE / 2.0f;
        const float across = (static_cast<float>(i % TEXTURE_SIDE) + 0.5f - MIDDLE) / MIDDLE;
        const float down = (static_cast<float>(i / TEXTURE_SIDE) + 0.5f - MIDDLE) / MIDDLE;
        const float form = isBump ? std::max(1.0f - across * across - down * down, 0.0f) : 1.0f;
        const uint32_t number = static_cast<uint32_t>(form * 255.0f + 0.5f);
        texels[i] = number | number << 8 | number << 16 | 0xFF000000;
    }

    return texels;
}

/** A scene, a particle before it, and what bends it. */
class Glass {
    public:
    Glass(Test& test, const Files& files) : m_test(test) {
        test.MakeTargets(SIDE, SIDE);
        this->m_pass.Create(test.context, test.frames, test.bindless, test.pipelines, std::make_shared<TranslatedPrograms>([files](const std::string& name, size_t most, std::vector<std::byte>& bytes) {
            const auto found = files.find(name);
            bytes = found != files.end() && found->second.size() <= most ? found->second : Bytes();
            return !bytes.empty();
        }, std::string()));
        ImageDesc scene;
        scene.format = VK_FORMAT_B8G8R8A8_UNORM;
        scene.width = scene.height = SIDE;
        scene.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        scene.name = "Scene to bend";
        this->m_scene = test.context.CreateImage(scene);
        this->m_readback = test.context.CreateBuffer(SIDE * SIDE * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Bent pixels");
        ImageDesc away;
        away.format = VK_FORMAT_R32_SFLOAT;
        away.width = away.height = SIDE;
        away.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        this->m_away = test.context.CreateImage(away);
        this->m_awaySlot = test.bindless.AddImage(this->m_away.view);
        ImageDesc bump;
        bump.format = VK_FORMAT_R8G8B8A8_UNORM;
        bump.width = bump.height = TEXTURE_SIDE;
        bump.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        this->m_bump = test.context.CreateImage(bump);
        this->m_bumpSlot = test.bindless.AddImage(this->m_bump.view);
        this->m_flat = test.context.CreateImage(bump);
        this->m_flatSlot = test.bindless.AddImage(this->m_flat.view);
        this->Upload(this->m_flat, Form(false), VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        SamplerDesc sampler;
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        Modern::SceneFrame& frame = this->m_picture.frame;
        frame.frame.layerSampler = frame.frame.clampSampler = frame.clampUSampler = frame.clampVSampler = frame.clampBothSampler = frame.nearestSampler = test.bindless.Sampler(sampler);
        frame.black = Bindless::BLACK_SLOT;
        frame.viewDepth = this->m_awaySlot;
        // The edges of the picture are as far to the side as the place is along the view.
        frame.frame.viewToClip = {};
        frame.frame.viewToClip.m[10] = frame.frame.viewToClip.m[11] = 1.0f;
        frame.frame.viewToClip.m[14] = -NEAR_CLIP;
        frame.frame.viewToClip.m[15] = 0.0f;
        this->m_picture.scene.targets = { VK_FORMAT_B8G8R8A8_UNORM, test.depth.format };
        this->SetSize(SIDE);

        for (uint32_t i = 0; i < this->m_corners.size(); i++) {
            constexpr std::array<uint32_t, 6> ORDER = { 0, 1, 2, 2, 1, 3 };
            const uint32_t corner = ORDER[i];
            const float across = corner & 1 ? 1.0f : 0.0f;
            const float down = corner & 2 ? 1.0f : 0.0f;
            constexpr float HALF = PARTICLE_AWAY * (LAST - FIRST) / static_cast<float>(SIDE);
            Modern::BendVertex& vertex = this->m_corners[i];
            vertex = { { (across * 2.0f - 1.0f) * HALF, (1.0f - down * 2.0f) * HALF, PARTICLE_AWAY }, { 1.0f, 1.0f, 1.0f, 1.0f }, { across, down }, { across, down }, { across, down }, {} };
        }

        this->m_draw = { 0, static_cast<uint32_t>(this->m_corners.size()), { this->m_bumpSlot, true, true } };
        this->m_picture.vertices = this->m_corners;
        this->m_picture.draws = { &this->m_draw, 1 };
        this->Fill(false, BEHIND);
    }

    ~Glass() {
        this->m_test.frames.Finish();
        this->m_pass.Destroy();
        this->m_test.bindless.RemoveImage(this->m_bumpSlot);
        this->m_test.bindless.RemoveImage(this->m_flatSlot);
        this->m_test.bindless.RemoveImage(this->m_awaySlot);
        this->m_test.context.DestroyImage(this->m_scene);
        this->m_test.context.DestroyImage(this->m_bump);
        this->m_test.context.DestroyImage(this->m_flat);
        this->m_test.context.DestroyImage(this->m_away);
        this->m_test.context.DestroyBuffer(this->m_readback);
    }

    Glass(const Glass&) = delete;
    Glass& operator=(const Glass&) = delete;

    /// The scene is the upper left corner of the picture, SIDE at most.
    void SetSize(uint32_t side) {
        BendingScene& to = this->m_picture.scene;
        this->m_picture.frame.frame.width = this->m_picture.frame.frame.height = to.width = to.height = side;
        // As every draw of the client: up is up, and half a pixel off.
        const float whole = static_cast<float>(side);
        to.viewport = { 0.5f, whole + 0.5f, whole, -whole, 0.0f, 1.0f };
        to.scissor.extent = { side, side };
    }

    /// The same particle in two parts, a triangle each, one flat and one a drop. The first is the upper left one.
    void SetTwo(bool isFirstFlat) {
        for (uint32_t i = 0; i < this->m_two.size(); i++) {
            this->m_two[i] = { i * 3, 3, { (i == 0) == isFirstFlat ? this->m_flatSlot : this->m_bumpSlot, true, true } };
        }

        this->m_picture.draws = this->m_two;
    }

    void SetOne() { this->m_picture.draws = { &this->m_draw, 1 }; }

    void Upload(Image& image, const Pixels& pixels, VkPipelineStageFlags2 stage, VkAccessFlags2 access, VkImageLayout layout) {
        const VkCommandBuffer commands = this->m_test.frames.Commands();
        const VkDeviceSize bytes = pixels.size() * sizeof(uint32_t);
        const Slice slice = this->m_test.frames.Upload(bytes, 16);
        memcpy(slice.data, pixels.data(), bytes);
        VkBufferImageCopy region = {};
        region.bufferOffset = slice.offset;
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { image.width, image.height, 1 };
        Transition(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdCopyBufferToImage(commands, slice.buffer, image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        Transition(commands, image, layout, stage, access);
    }

    /// The form of the glass, and how far away everything solid is.
    void Fill(bool isBump, float away) {
        constexpr VkImageLayout READ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        this->Upload(this->m_bump, Form(isBump), VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, READ);
        uint32_t number;
        memcpy(&number, &away, sizeof(number));
        this->Upload(this->m_away, Pixels(SIDE * SIDE, number), VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, READ);
    }

    /// Frames until the pass can draw or nothing is on its way, 20 seconds at most.
    BendingPass::State Wait(const Modern::BendSettings& settings = {}, const Modern::BendHas& has = {}) {
        BendingPass::State state = BendingPass::State::Loading;

        for (uint32_t i = 0; i < 20000 && state == BendingPass::State::Loading; i++) {
            state = this->m_pass.Find(settings, has, this->m_picture.scene.targets);
            this->m_test.frames.Submit();
            std::this_thread::sleep_for(std::chrono::milliseconds(state == BendingPass::State::Loading ? 1 : 0));
        }

        return state;
    }

    /// @return the scene as it is afterwards
    Pixels Bend(const Pixels& scene, const Modern::BendSettings& settings = {}, const Modern::BendHas& has = {}) {
        this->Upload(this->m_scene, scene, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        this->m_wasReady = this->m_pass.Prepare(settings, has, this->m_picture);
        // The pass of these targets clears the depth, and leaves the states of a draw.
        this->m_test.BeginPass();
        const VkCommandBuffer commands = this->m_test.frames.Commands();
        vkCmdEndRendering(commands);

        if (this->m_wasReady) {
            this->m_test.bindless.Bind(commands);
            this->m_pass.DrawHeights(commands, { &this->m_test.depth, 0 });
            this->m_pass.CopyScene(commands, this->m_scene, 0);
            Transition(commands, this->m_scene, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            VkRenderingAttachmentInfo colour = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
            colour.imageView = this->m_scene.targetViews[0];
            colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colour.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
            Transition(commands, this->m_test.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
            depth.imageView = this->m_test.depth.targetViews[0];
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
            rendering.renderArea.extent = { SIDE, SIDE };
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachments = &colour;
            rendering.pDepthAttachment = &depth;
            vkCmdBeginRendering(commands, &rendering);
            vkCmdSetDepthTestEnable(commands, VK_FALSE);
            vkCmdSetDepthWriteEnable(commands, VK_FALSE);
            this->m_pass.Apply(commands);
            vkCmdEndRendering(commands);
        }

        Transition(commands, this->m_scene, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy region = {};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { SIDE, SIDE, 1 };
        vkCmdCopyImageToBuffer(commands, this->m_scene.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, this->m_readback.handle, 1, &region);
        VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commands, &dependency);
        this->m_test.frames.Finish();
        Pixels result(SIDE * SIDE);
        memcpy(result.data(), this->m_readback.mapped, result.size() * sizeof(uint32_t));
        return result;
    }

    BendingPass m_pass;
    BendingPicture m_picture;
    std::array<Modern::BendVertex, 6> m_corners;
    BendingDraw m_draw;
    bool m_wasReady = false;

    private:
    Test& m_test;
    Image m_scene;
    Image m_away;
    Image m_bump;
    /// Always a flat one.
    Image m_flat;
    std::array<BendingDraw, 2> m_two;
    uint32_t m_awaySlot = 0;
    uint32_t m_bumpSlot = 0;
    uint32_t m_flatSlot = 0;
    Buffer m_readback;
};

/// Whether the ramp is moved to one side left of the middle of the glass and to the other side right of it, the same up and down, and
/// stays where the glass is not.
///
/// @param least  how far at the mean, in pixels
/// @param side   of the scene, in the upper left corner of the picture
bool IsBent(const Pixels& result, double least, uint32_t side = SIDE) {
    const uint32_t first = side / 4;
    const uint32_t last = side - side / 4;
    const Pixels scene = Ramp();
    // How far the two colours are from where they were, in pixels: left and right, above and below.
    std::array<double, 2> across = {};
    std::array<double, 2> down = {};
    uint32_t moved = 0;
    uint32_t others = 0;

    for (uint32_t i = 0; i < result.size(); i++) {
        const uint32_t x = i % SIDE;
        const uint32_t y = i / SIDE;

        if (result[i] == scene[i]) {
            continue;
        }

        // The half pixel of the viewport lets the glass reach one further.
        if (x < first || x > last || y < first || y > last) {
            others++;
            continue;
        }

        moved++;
        across[x > side / 2] += (static_cast<double>(result[i] & 0xFF) - static_cast<double>(scene[i] & 0xFF)) / 2.0;
        down[y > side / 2] += (static_cast<double>(result[i] >> 8 & 0xFF) - static_cast<double>(scene[i] >> 8 & 0xFF)) / 2.0;
    }

    const double most = std::max(moved, 1u) / 2.0;
    printf("  %u pixels moved, %u outside of the glass; left %.2f, right %.2f, above %.2f, below %.2f pixels\n", moved, others, across[0] / most, across[1] / most, down[0] / most, down[1] / most);
    const auto isOpposite = [most, least](const std::array<double, 2>& sides) { return sides[0] * sides[1] < 0.0 && std::fabs(sides[0]) > most * least && std::fabs(sides[1]) > most * least; };
    // A drop is the same thing up and across.
    return moved > 200 && others == 0 && isOpposite(across) && isOpposite(down) && across[0] * down[0] > 0.0;
}

/// What both kinds of programs do.
void CheckSteps(Glass& glass, double least) {
    Expect(glass.Wait() == BendingPass::State::Ready && !glass.m_pass.Bytes(), "the programs that bend are made from files, and no picture yet");
    const Pixels noise = Noise();
    Expect(glass.Bend(noise) == noise && glass.m_wasReady, "a glass that is flat leaves the scene to the byte");
    Expect(glass.m_pass.Bytes() == SIDE * SIDE * 6, "the pictures have the size of the scene");
    glass.Fill(true, BEHIND);
    Expect(IsBent(glass.Bend(Ramp()), least) && glass.m_wasReady, "a drop moves what is behind it, and nothing else");
    glass.Fill(true, BEFORE);
    Expect(glass.Bend(noise) == noise && glass.m_wasReady, "one behind a solid thing bends nothing");
    glass.Fill(true, BEHIND);
    Expect(glass.Wait({}, { false }) == BendingPass::State::Ready && IsBent(glass.Bend(Ramp(), {}, { false }), least), "without the picture of the depth it is held by the depth buffer, and bends as well");
}

/// How many pixels are not those of the ramp, in the upper left half of the picture and in the other one.
std::array<uint32_t, 2> MovedInHalves(const Pixels& result) {
    const Pixels scene = Ramp();
    std::array<uint32_t, 2> moved = {};

    for (uint32_t i = 0; i < result.size(); i++) {
        // Nothing is said of what lies between the two.
        const int32_t past = static_cast<int32_t>(i % SIDE + i / SIDE) - static_cast<int32_t>(SIDE);
        moved[past > 0] += result[i] != scene[i] && std::abs(past) > 6;
    }

    return moved;
}

void CheckSizeAndTextures(Glass& glass, double least) {
    constexpr uint32_t SMALLER = SIDE / 2;
    glass.SetSize(SMALLER);
    const bool isSmallerBent = IsBent(glass.Bend(Ramp()), least / 2.0, SMALLER);
    const uint64_t bytes = glass.m_pass.Bytes();
    glass.SetSize(SIDE);
    Expect(isSmallerBent && bytes == SMALLER * SMALLER * 6 && IsBent(glass.Bend(Ramp()), least) && glass.m_pass.Bytes() == SIDE * SIDE * 6, "a scene of another size has pictures of its size, and is bent as a whole one");
    glass.SetTwo(true);
    const std::array<uint32_t, 2> after = MovedInHalves(glass.Bend(Ramp()));
    glass.SetTwo(false);
    const std::array<uint32_t, 2> before = MovedInHalves(glass.Bend(Ramp()));
    glass.SetOne();
    printf("  %u and %u pixels moved, then %u and %u\n", after[0], after[1], before[0], before[1]);
    Expect(!after[0] && after[1] > 200 && before[0] > 200 && !before[1], "two particles in one view have a texture each");
}

void CheckMemory(Test& test, Glass& glass, double least) {
    const Pixels noise = Noise();
    const auto now = std::chrono::steady_clock::now();
    glass.m_pass.Update(now);
    glass.m_pass.Update(now + BendingPass::KEPT_FOR / 2);
    const bool isKept = glass.m_pass.Bytes() != 0;
    glass.m_pass.Update(now + BendingPass::KEPT_FOR * 2);
    Expect(isKept && !glass.m_pass.Bytes(), "the pictures go some seconds after the last particle");
    const std::span<const BendingDraw> draws = glass.m_picture.draws;
    glass.m_picture.draws = {};
    Expect(glass.Bend(noise) == noise && !glass.m_wasReady && !glass.m_pass.Bytes(), "a view without such a particle has no step and takes nothing");
    glass.m_picture.draws = draws;
    Expect(glass.Bend(noise, { 0 }) == noise && !glass.m_wasReady && !glass.m_pass.Bytes(), "nor does one with the setting at 0");
    Expect(glass.Bend(noise, {}, { true, true, true }) == noise && !glass.m_wasReady && !glass.m_pass.Bytes(), "nor one under a liquid");
    const VkRect2D whole = glass.m_picture.scene.scissor;
    glass.m_picture.scene.scissor = { { 0, 0 }, { 8, 8 } };
    Expect(glass.Bend(noise) == noise && !glass.m_wasReady && !glass.m_pass.Bytes(), "nor one whose particles are outside of what is drawn");
    glass.m_picture.scene.scissor = whole;
#ifdef WOWDECOMP_DEBUG_FEATURES

    for (const char* const refused : { "Bending heights", "Bending scene copy" }) {
        test.context.m_refuses = [refused](const char* name) { return name && !strcmp(name, refused); };
        Expect(glass.Bend(noise) == noise && !glass.m_wasReady && !glass.m_pass.Bytes(), "a card that refuses a picture bends nothing");
        test.context.m_refuses = nullptr;
        bool isBack = false;

        for (uint32_t i = 0; i < 1000 && !isBack; i++) {
            test.frames.Submit();
            isBack = glass.m_pass.Prepare({}, {}, glass.m_picture);
        }

        Expect(isBack && IsBent(glass.Bend(Ramp()), least), "and it bends again some frames later, when it can");
        glass.m_pass.Leave();
    }

#endif
    Expect(glass.Wait({ 1 }) == BendingPass::State::Ready && IsBent(glass.Bend(Ramp(), { 1 }), least) && glass.m_pass.Bytes() == SIDE * SIDE * 4 + SIDE * SIDE / 2, "with the setting at 1 the heights have half the size");
}

} // namespace

void CheckBending(Test& test, const char* folder) {
    {
        Glass glass(test, {});
        Expect(glass.Wait() == BendingPass::State::Never && !glass.m_pass.Waiting() && !glass.m_pass.Bytes(), "without the files nothing is bent, and no memory is taken");
        const Pixels noise = Noise();
        Expect(glass.Bend(noise) == noise && !glass.m_wasReady, "and the scene stays");
    }

    Files files;
    const bool isMade = MakeFiles(files);
    Expect(isMade, "the small programs that bend are compiled");

    if (isMade) {
        Glass glass(test, files);
        CheckSteps(glass, OF_THESE);
        CheckSizeAndTextures(glass, OF_THESE);
        CheckMemory(test, glass, OF_THESE);
    }

    if (folder) {
        for (auto& [name, bytes] : files) {
            bytes = ModernProgramsTest::ReadFile(std::filesystem::path(folder) / name);
        }

        Glass glass(test, files);
        CheckSteps(glass, OF_THE_PLAYERS);
    }
}
