// The plants of the ground (vulkan/Grass.h): which of them the card keeps for a view, against the same choice made here, what is made again
// and what is not, the picture of the lamps, and the memory. The checks work on files made here, with small programs that show what they
// are given; with the folder of a player's files on the command line these draw a lawn too.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <numbers>
#include <set>
#include <thread>
#include "Shaders/LayerVs.h"
#include "Shaders/ReadDepthPs.h"
#include "engine/graphics/device/modern-programs/Grass.h"
#include "engine/graphics/device/vulkan/Buildings.h"
#include "engine/graphics/device/vulkan/Grass.h"
#include "engine/graphics/device/vulkan/ScreenPasses.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/world-programs/GrassRecords.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;

extern uint32_t s_logLines;

namespace {

namespace fs = std::filesystem;
namespace Modern = ModernPrograms;
using ModernProgramsTest::Bytes;
using Clock = std::chrono::steady_clock;
using Files = std::map<std::string, Bytes>;

constexpr uint32_t SIDE = 128;
constexpr float PLANT_SIDE = 1.0f;

/// Red: the picture of the model. Green: the light of the lamps. Blue: the alpha of the colour of the ground, where a baked shadow is asked for.
const char* const PLANT_VERTEX = R"(
cbuffer Places : register(b1) { float4 toView[4]; float4 scale; float4 lampSquare; };
cbuffer Projection : register(b4) { float4 toClip[4]; };
struct In {
    float3 position : P0; float2 texel : P1; float2 sways : P2; float2 second : P3; float4 normal : P4; float4 colour : P5; float4 again : P6; float3 place : P7; float4 turn : P8; float4 size : P9;
};
struct Out { float4 position : SV_Position; float2 texel : A; float2 lamps : B; float4 colour : C; float away : D; };
Out main(In input) {
    float3 at = input.place + input.position * input.size.x * 2 * scale.x;
    float4 view = float4(at.x * toView[0].xyz + at.y * toView[1].xyz + at.z * toView[2].xyz + toView[3].xyz, 1);
    Out result;
    result.position = float4(dot(toClip[0], view), dot(toClip[1], view), dot(toClip[2], view), dot(toClip[3], view));
    result.texel = input.texel;
    result.lamps = (input.place.xy - lampSquare.xy) * lampSquare.z;
    result.colour = input.colour;
    result.away = view.z;
    return result;
}
)";

const char* const PLANT_PIXEL = R"(
cbuffer Surface : register(b1) { float4 surface; };
Texture2D image : register(t0);
Texture2D lamps : register(t1);
SamplerState repeats : register(s0);
SamplerState clamps : register(s1);
struct In { float4 position : SV_Position; float2 texel : A; float2 lampsAt : B; float4 colour : C; float away : D; };
float4 main(In input) : SV_Target {
    return float4(image.Sample(repeats, input.texel).r, lamps.SampleLevel(clamps, float2(0.5, 0.5), 0).r, surface.z != 0 ? input.colour.a : 0, 1);
}
)";

/// The same with the distance along the view in a second target.
const char* const PLANT_DEPTH_PIXEL = R"(
Texture2D image : register(t0);
SamplerState repeats : register(s0);
struct In { float4 position : SV_Position; float2 texel : A; float2 lampsAt : B; float4 colour : C; float away : D; };
struct Out { float4 colour : SV_Target0; float away : SV_Target1; };
Out main(In input) {
    Out result;
    result.colour = float4(image.Sample(repeats, input.texel).r, 0, 0, 1);
    result.away = input.away;
    return result;
}
)";

const char* const GROUND_VERTEX = R"(
cbuffer Places : register(b1) { float4 toAbove[3]; float4 unread; float4 toSquare[4]; };
struct Out { float4 position : SV_Position; float down : A; float3 normal : B; };
Out main(float3 place : P0, float3 normal : P1) {
    float4 at = float4(place, 1);
    float4 above = float4(dot(toAbove[0], at), dot(toAbove[1], at), dot(toAbove[2], at), 1);
    Out result;
    result.position = float4(dot(toSquare[0], above), dot(toSquare[1], above), dot(toSquare[2], above), dot(toSquare[3], above));
    result.down = above.z;
    result.normal = normal;
    return result;
}
)";

const char* const GROUND_PIXEL = R"(
struct In { float4 position : SV_Position; float down : A; float3 normal : B; };
struct Out { float down : SV_Target0; float4 normal : SV_Target1; };
Out main(In input) {
    Out result;
    result.down = input.down;
    result.normal = float4(input.normal * 0.5 + 0.5, 1);
    return result;
}
)";

const char* const LAMPS_VERTEX = R"(
struct Out { float4 position : SV_Position; float2 texel : A; };
Out main(float3 place : P0, float2 square : P1, float2 texel : P2) {
    Out result;
    result.position = float4(place, 1);
    result.texel = texel;
    return result;
}
)";

/// The number of the lamps of the first cell, over 8, where there is ground.
const char* const LAMPS_PIXEL = R"(
Texture2D normals : register(t0);
Texture2D down : register(t1);
struct Lamp { float4 rows[12]; };
StructuredBuffer<Lamp> lamps : register(t2);
Buffer<uint> cells : register(t3);
struct In { float4 position : SV_Position; float2 texel : A; };
float4 main(In input) : SV_Target {
    uint count = cells[0];
    bool hasGround = down.Load(int3(input.position.xy, 0)).r > 0 && normals.Load(int3(input.position.xy, 0)).b > 0.9;
    return float4(hasGround ? count / 8.0 * lamps[cells[count]].rows[7].w : 0, 0, 0, 1);
}
)";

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

/// The names of all files a lawn with lamps asks for, with the small program of each.
std::map<std::string, std::pair<const char*, const char*>> Sources() {
    std::map<std::string, std::pair<const char*, const char*>> sources;
    const auto add = [&sources](const Modern::ProgramPair& pair, const char* vertex, const char* pixel) {
        sources[TranslatedPrograms::FileName(pair.vertex.container, Modern::Stage::Vertex)] = { vertex, "vs_6_0" };
        sources[TranslatedPrograms::FileName(pair.pixel.container, Modern::Stage::Pixel)] = { pixel, "ps_6_0" };
    };
    add(Modern::ChooseGrassPrograms({}, { false, false }, { Modern::LightSource::Cells, false }), PLANT_VERTEX, PLANT_PIXEL);
    Modern::GrassLampInputs inputs;
    inputs.lampLists = true;
    const Modern::GrassLampPlan plan = Modern::PlanGrassLamps({}, {}, {}, inputs, {});

    for (uint32_t i = 0; i < plan.drawCount; i++) {
        const bool isGround = plan.draws[i].step == Modern::GrassLampStep::Ground;
        add(plan.draws[i].programs, isGround ? GROUND_VERTEX : LAMPS_VERTEX, isGround ? GROUND_PIXEL : LAMPS_PIXEL);
    }

    return sources;
}

/// The entries of the programs of the plants that write their distance along the view.
std::set<uint32_t> DepthEntries() {
    Modern::GrassWays ways;
    ways.depthTarget = true;
    return { Modern::ChooseGrassPrograms({}, ways, { Modern::LightSource::Cells, false }).pixel.entry, Modern::ChooseGrassPrograms({}, ways, { Modern::LightSource::Cells, true }).pixel.entry };
}

/// A file for each of them, with its program at every entry.
bool MakeFiles(Files& files) {
    const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);

    for (const auto& [name, source] : Sources()) {
        Bytes program;
        std::string message;

        if (!compiler.Compile(source.first, source.second, program, message)) {
            printf("  %s: %s\n", name.c_str(), message.c_str());
            return false;
        }

        std::vector<Bytes> programs = { program };
        std::vector<uint32_t> entries(64, 0);

        if (source.first == PLANT_PIXEL) {
            if (!compiler.Compile(PLANT_DEPTH_PIXEL, source.second, programs.emplace_back(), message)) {
                printf("  %s: %s\n", name.c_str(), message.c_str());
                return false;
            }

            std::ranges::for_each(DepthEntries(), [&entries](uint32_t entry) { entries[entry] = 1; });
        }

        files[name] = ModernProgramsTest::MakeContainer(programs, entries);
    }

    return true;
}

/** Chunks of flat ground with a lawn, in front of an eye that looks along the first axis of the world. */
class Lawn {
    public:
    static constexpr uint32_t CHUNKS_ACROSS = 5;
    static constexpr uint32_t CHUNKS_DOWN = 4;
    static constexpr uint32_t PLANTS = 512;
    static constexpr uint32_t MODELS = 3;
    static constexpr std::array<uint8_t, MODELS> REDS = { 255, 170, 85 };
    static constexpr float ORIGIN_STEP = 256.0f;
    /// Far from the middle of the world, where a place in one float is rounded.
    static constexpr Modern::Vector3 EYE = { -8212.0f, 5120.0f, 82.0f };

    Lawn(Test& test, std::shared_ptr<TranslatedPrograms> programs) : m_test(test) {
        test.MakeTargets(SIDE, SIDE);
        this->m_buildings.Create(test.context, test.frames, test.bindless, test.pipelines, programs);
        this->m_programs = programs;
        this->m_grass.Create(test.context, test.frames, test.bindless, test.pipelines, programs);
        Modern::BuildingFrame& scene = this->m_picture.frame;
        SamplerDesc sampler;
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        scene.frame.layerSampler = scene.clampUSampler = scene.clampVSampler = test.bindless.Sampler(sampler);
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        scene.frame.clampSampler = scene.clampBothSampler = test.bindless.Sampler(sampler);
        sampler.compare = true;
        scene.shadowSampler = test.bindless.Sampler(sampler);
        scene.frame.width = scene.frame.height = SIDE;
        scene.frame.light0 = scene.frame.light1 = scene.frame.fogGrid = Bindless::BLACK_SLOT;
        scene.frame.viewToClip = {};
        scene.frame.viewToClip.m[10] = 1.0f;
        scene.frame.viewToClip.m[11] = 1.0f;
        scene.frame.viewToClip.m[14] = -0.1f;
        scene.frame.viewToClip.m[15] = 0.0f;
        scene.frame.light.skyAmbient = scene.frame.light.horizonAmbient = scene.frame.light.groundAmbient = { 0.2f, 0.2f, 0.2f };
        this->m_picture.ways = { Modern::BuildingLightSource::Cells, false };
        for (uint32_t i = 0; i < REDS.size(); i++) {
            this->MakePicture(i);
        }

        this->Look(EYE);
        this->m_settings.groundEffectDist = 60.0f;
        this->m_settings.groundEffectFade = 50.0f;
        this->m_settings.lampPictureSize = 256;
    }

    ~Lawn() {
        this->m_test.frames.Finish();
        this->m_grass.Destroy();
        this->m_buildings.Destroy();
        for (uint32_t i = 0; i < REDS.size(); i++) {
            this->m_test.bindless.RemoveImage(this->m_slots[i]);
            this->m_test.context.DestroyImage(this->m_images[i]);
        }
    }

    Lawn(const Lawn&) = delete;
    Lawn& operator=(const Lawn&) = delete;

    /// A picture of one colour: how red it is differs, and the first one is white.
    void MakePicture(uint32_t number) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        Image& image = this->m_images[number];
        image = this->m_test.context.CreateImage(desc);
        const VkCommandBuffer uploads = this->m_test.frames.Uploads();
        Transition(uploads, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        const VkClearColorValue colour = { { static_cast<float>(REDS[number]) / 255.0f, 1.0f, 1.0f, 1.0f } };
        const VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(uploads, image.handle, image.layout, &colour, 1, &all);
        Transition(uploads, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        this->m_slots[number] = this->m_test.bindless.AddImage(image.view);
    }

    void Look(const Modern::Vector3& eye) {
        Modern::Frame& frame = this->m_picture.frame.frame;
        frame.groundToView.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
        frame.origin = eye;

        // As the plants have it: it stays until the eye is a step away.
        if (std::max({ std::fabs(eye.x - this->m_origin.x), std::fabs(eye.y - this->m_origin.y), std::fabs(eye.z - this->m_origin.z) }) > ORIGIN_STEP) {
            this->m_origin = { std::round(eye.x / ORIGIN_STEP) * ORIGIN_STEP, std::round(eye.y / ORIGIN_STEP) * ORIGIN_STEP, std::round(eye.z / ORIGIN_STEP) * ORIGIN_STEP };
        }
    }

    /// @return whether every model has its number
    bool AddModels() {
        constexpr float HALF = PLANT_SIDE / 2.0f;
        // A square that faces the eye.
        std::array<Modern::GrassVertex, 4> vertices;

        for (uint32_t i = 0; i < 4; i++) {
            vertices[i].place = { 0.0f, i & 1 ? HALF : -HALF, i & 2 ? PLANT_SIDE : 0.0f };
            vertices[i].texture = { i & 1 ? 1.0f : 0.0f, i & 2 ? 0.0f : 1.0f };
        }

        constexpr std::array<uint16_t, 6> INDICES = { 0, 2, 1, 1, 2, 3 };
        bool right = true;

        for (uint32_t i = 0; i < MODELS; i++) {
            // The last one has a side alone, seen from the eye.
            right &= this->m_grass.AddModel({ vertices, INDICES, i == MODELS - 1 }) == i;
        }

        return right;
    }

    bool AddChunk(uint32_t number) {
        const uint32_t row = number / CHUNKS_ACROSS;
        const uint32_t column = number % CHUNKS_ACROSS;
        std::vector<Modern::GrassPlant> list;

        for (uint32_t i = 0; i < PLANTS; i++) {
            Modern::GrassPlant& plant = list.emplace_back();
            plant.density = static_cast<uint8_t>(i * Modern::GRASS_FULL_DENSITY / PLANTS);
            plant.row = static_cast<uint8_t>(i * 5 % 8);
            plant.column = static_cast<uint8_t>(i / 8 % 8);
            plant.doodad = static_cast<uint8_t>(i % MODELS);
            plant.down = static_cast<float>(i * 101 % 512) / 512.0f * Modern::GRASS_CELL_SIDE;
            plant.across = static_cast<float>(i * 211 % 512) / 512.0f * Modern::GRASS_CELL_SIDE;
            plant.size = 0.5f + static_cast<float>(i % 4) * 0.25f;
        }

        constexpr std::array<Modern::GrassDoodad, MODELS> DOODADS = { { { 0 }, { 1 }, { 2 } } };
        const std::vector<float> heights(Modern::GRASS_CHUNK_VERTICES, 0.0f);
        std::vector<int8_t> normals(static_cast<size_t>(Modern::GRASS_CHUNK_VERTICES) * 3, 0);

        for (size_t i = 2; i < normals.size(); i += 3) {
            normals[i] = 127;
        }

        Modern::GrassChunk chunk;
        chunk.row = row;
        chunk.column = column;
        // The first line of them is around the eye.
        chunk.corner = { EYE.x + Modern::GRASS_CHUNK_SIDE * (static_cast<float>(CHUNKS_DOWN - row) - 0.5f), EYE.y + Modern::GRASS_CHUNK_SIDE * (2.5f - static_cast<float>(column)), EYE.z - 2.0f };
        chunk.heights = heights;
        chunk.doodads = DOODADS;
        std::vector<Modern::GrassInstance> plants(list.size());
        std::array<Modern::GrassRun, Modern::GRASS_MAX_RUNS> runs;
        Modern::GrassPlanted planted;

        if (!Modern::PlantGrass(chunk, list, {}, plants, runs, planted) || planted.plants != PLANTS) {
            return false;
        }

        if (this->m_bakedShadow) {
            for (Modern::GrassInstance& plant : plants) {
                plant.colour[3] = 0;
            }
        }

        for (Modern::GrassInstance& plant : plants) {
            std::ranges::copy(this->m_colour, plant.colour.begin());
        }

        const uint32_t added = this->m_grass.AddChunk({ chunk.corner, plants, std::span(runs).first(planted.runs), Modern::GRASS_FULL_DENSITY, heights, normals });

        if (added == GrassRenderer::NONE) {
            return false;
        }

        this->m_chunks.push_back({ added, chunk.corner, plants, { runs.begin(), runs.begin() + planted.runs } });
        this->m_shown.push_back({ added, Modern::GRASS_FULL_DENSITY });
        return true;
    }

    bool AddAll() {
        bool right = this->AddModels();

        for (uint32_t i = 0; i < CHUNKS_ACROSS * CHUNKS_DOWN; i++) {
            right &= this->AddChunk(i);
        }

        return right;
    }

    TargetFormats Targets() const { return { this->m_test.desc.colorFormat, this->m_test.desc.depthFormat, this->m_test.depth.samples, { this->m_depthFormat } }; }

    /// Frames until the programs are there, those of the ways of the view as well, 20 seconds at most.
    bool WaitForPrograms() {
        this->Prepare();
        const Clock::time_point start = Clock::now();

        while (MillisecondsSince(start) < 20000.0) {
            const Clock::time_point call = Clock::now();
            const bool isReady = this->m_grass.HasPrograms(this->m_settings, this->Targets()) && this->Prepare();
            this->m_worst = std::max(this->m_worst, MillisecondsSince(call));

            this->m_test.frames.Submit();

            if (isReady) {
                return true;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return false;
    }

    bool Prepare() {
        this->m_buildings.ShareScene();
        this->m_buildings.Prepare(this->m_picture, this->Targets(), {});
        GrassView view;
        view.settings = this->m_settings;
        view.chunks = this->m_shown;
        view.hasLamps = !this->m_picture.lamps.empty();
        view.lampStamp = this->m_lampStamp;
        std::array<uint32_t, MODELS> pictures;

        for (uint32_t i = 0; i < MODELS; i++) {
            pictures[i] = this->m_hasPicture[i] ? this->m_slots[this->m_isColoured ? i : 0] : 0;
        }

        return this->m_grass.Prepare({ view, this->m_buildings.Scene(), pictures }, this->Targets());
    }

    void Draw() { this->DrawIn(this->m_test.BeginPass()); }

    /// In a pass that has begun, which it ends.
    void DrawIn(VkCommandBuffer commands) {
        for (uint32_t i = 0; i < this->m_grass.PartCount(); i++) {
            vkCmdSetCullMode(commands, this->m_grass.IsOneSided(i) ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE);
            this->m_grass.Draw(commands, i);
        }

        vkCmdEndRendering(commands);
    }

    bool Show() {
        const bool isDrawn = this->Prepare();
        this->Draw();
        this->m_test.ReadBack();
        return isDrawn;
    }

    /// What is on the card in a buffer.
    std::vector<std::byte> Read(const Buffer& from) {
        if (!from.handle) {
            return {};
        }

        Buffer to = this->m_test.context.CreateBuffer(from.size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Grass read");
        const VkCommandBuffer commands = this->m_test.frames.Commands();
        VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commands, &dependency);
        const VkBufferCopy region = { 0, 0, from.size };
        vkCmdCopyBuffer(commands, from.handle, to.handle, 1, &region);
        vkCmdPipelineBarrier2(commands, &dependency);
        this->m_test.frames.Finish();
        std::vector<std::byte> bytes(from.size);
        memcpy(bytes.data(), to.mapped, bytes.size());
        this->m_test.context.DestroyBuffer(to);
        return bytes;
    }

    struct Chunk {
        uint32_t number = 0;
        Modern::Vector3 corner;
        std::vector<Modern::GrassInstance> plants;
        std::vector<Modern::GrassRun> runs;
    };

    Test& m_test;
    /// Of a second colour target, VK_FORMAT_UNDEFINED for none.
    VkFormat m_depthFormat = VK_FORMAT_UNDEFINED;
    Buildings m_buildings;
    BuildingPicture m_picture;
    Grass m_grass;
    std::shared_ptr<TranslatedPrograms> m_programs;
    std::array<Image, MODELS> m_images;
    std::array<uint32_t, MODELS> m_slots = {};
    /// Each model has a picture of its own.
    bool m_isColoured = false;
    Modern::Vector3 m_origin;
    std::array<bool, MODELS> m_hasPicture = { true, true, true };
    Modern::GrassSettings m_settings;
    std::vector<Chunk> m_chunks;
    std::vector<GrassChunkDrawn> m_shown;
    uint64_t m_lampStamp = 1;
    bool m_bakedShadow = false;
    /// Of the ground, red, green, blue: 127 changes nothing.
    std::array<uint8_t, 3> m_colour = { 127, 127, 127 };
    double m_worst = 0.0;
};

/**
 * Compares the plants the card chose with those chosen here: a plant is there when its root is in the view, is not when it cannot reach
 * into it, and may be between the two.
 *
 * @return whether each model has them, in the order they were given
 */
bool HasRightPlants(Lawn& lawn, uint32_t density, uint32_t& drawn) {
    const std::vector<std::byte> drawBytes = lawn.Read(lawn.m_grass.DrawsOnCard());
    const std::vector<std::byte> plantBytes = lawn.Read(lawn.m_grass.PlantsOnCard());
    const Modern::Vector3 eye = lawn.m_picture.frame.frame.origin;
    const float farthest = lawn.m_settings.groundEffectDist;
    drawn = 0;

    if (drawBytes.size() < Lawn::MODELS * sizeof(VkDrawIndexedIndirectCommand)) {
        return false;
    }

    for (uint32_t model = 0; model < Lawn::MODELS; model++) {
        VkDrawIndexedIndirectCommand draw = {};
        memcpy(&draw, drawBytes.data() + model * sizeof(draw), sizeof(draw));
        std::vector<Modern::GrassInstance> chosen(draw.instanceCount);
        memcpy(chosen.data(), plantBytes.data() + draw.firstInstance * sizeof(Modern::GrassInstance), chosen.size() * sizeof(Modern::GrassInstance));
        drawn += draw.instanceCount;
        size_t at = 0;

        for (const Lawn::Chunk& chunk : lawn.m_chunks) {
            for (const Modern::GrassRun& run : chunk.runs) {
                for (uint32_t i = 0; run.model == model && i < Modern::GrassCount(run, {}, density); i++) {
                    const Modern::GrassInstance& plant = chunk.plants[run.first + i];
                    const float x = chunk.corner.x + plant.place[0] - eye.x;
                    const float y = chunk.corner.y + plant.place[1] - eye.y;
                    const float z = chunk.corner.z + plant.place[2] - eye.z;
                    const float distance = std::hypot(x, y, z);
                    // The sides of the view are at 45 degrees.
                    const float inside = std::min({ x - std::fabs(y), x - std::fabs(z) }) / std::numbers::sqrt2_v<float>;
                    const float reach = std::hypot(PLANT_SIDE, PLANT_SIDE / 2.0f) * static_cast<float>(plant.size) / 255.0f * 2.0f + GXVK_GRASS_SWAY;
                    const bool must = inside > 0.01f && distance < farthest - 0.01f;
                    const bool may = inside > -reach - 0.01f && distance < farthest + reach + 0.01f;
                    const bool is = at < chosen.size() && std::memcmp(&chosen[at].normal, &plant.normal, sizeof(plant) - sizeof(plant.place)) == 0;
                    // The next one on the card is this one when both are at the same place.
                    const Modern::Vector3& origin = lawn.m_origin;
                    const bool same = is && std::fabs(chosen[at].place[0] + origin.x - x - eye.x) < 0.01f && std::fabs(chosen[at].place[1] + origin.y - y - eye.y) < 0.01f
                        && std::fabs(chosen[at].place[2] + origin.z - z - eye.z) < 0.01f;

                    if ((must && !same) || (same && !may)) {
                        printf("  model %u, plant %zu of %zu: at %.2f %.2f %.2f from the eye, %s\n", model, at, chosen.size(), x, y, z, same ? "is there" : "is missing");
                        return false;
                    }

                    at += same;
                }
            }
        }

        if (at != chosen.size()) {
            printf("  model %u: %zu plants of %zu were given\n", model, at, chosen.size());
            return false;
        }
    }

    return true;
}

/// How many pixels a plant covers, and the largest green and the mean of the red among them.
struct Seen {
    uint32_t pixels = 0;
    uint32_t red = 0;
    uint32_t green = 0;
    uint32_t blue = 0;
};

Seen Look(const Test& test) {
    Seen seen;
    uint64_t sums[3] = {};

    for (uint32_t y = 0; y < SIDE; y++) {
        for (uint32_t x = 0; x < SIDE; x++) {
            const uint8_t* const pixel = test.Pixel(x, y);

            // Not the blue of an empty target.
            if (pixel[0] != 255 || pixel[1] || pixel[2]) {
                seen.pixels++;
                sums[0] += pixel[2];
                sums[1] += pixel[1];
                sums[2] += pixel[0];
            }
        }
    }

    if (seen.pixels) {
        seen.red = static_cast<uint32_t>(sums[0] / seen.pixels);
        seen.green = static_cast<uint32_t>(sums[1] / seen.pixels);
        seen.blue = static_cast<uint32_t>(sums[2] / seen.pixels);
    }

    return seen;
}

void CheckNothing(Test& test) {
    Lawn lawn(test, MakePrograms({}));
    const Clock::time_point start = Clock::now();
    bool isReady = false;

    while (!isReady && MillisecondsSince(start) < 200.0) {
        isReady = lawn.m_grass.HasPrograms(lawn.m_settings, lawn.Targets());
        test.frames.Submit();
    }

    Expect(!isReady && !lawn.m_grass.Counts().bytes, "without the files the plants are left to the caller, and take no memory");
}

void CheckChoice(Test& test, const Files& files) {
    const uint32_t lines = s_logLines;
    Lawn lawn(test, MakePrograms(files));
    const bool early = lawn.m_grass.HasPrograms(lawn.m_settings, lawn.Targets());
    Modern::GrassSettings none = lawn.m_settings;
    none.groundEffectDensity = 0;
    Expect(!early && lawn.WaitForPrograms() && !lawn.m_grass.HasPrograms(none, lawn.Targets()) && !lawn.m_grass.Counts().bytes,
        "the programs come after a while, and at a density of 0 nothing is drawn and nothing is kept");
    printf("  the longest wait for an answer %.2f ms\n", lawn.m_worst);
    Expect(lawn.AddAll(), "models and chunks are kept");
    const bool drawn = lawn.Show();
    const Seen seen = Look(test);
    const GrassCounts counts = lawn.m_grass.Counts();
    uint32_t plants = 0;
    const bool right = HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants);
    printf("  %u plants drawn of %u in %u draws, %u pixels, %.1f MB\n", plants, counts.plants, counts.draws, seen.pixels, static_cast<double>(counts.bytes) / 1048576.0);
    Expect(drawn && counts.draws == Lawn::MODELS && counts.plants == Lawn::PLANTS * lawn.m_chunks.size() && lawn.m_grass.PartCount() == 0, "a model is one draw, for the submission it was made ready in");
    Expect(right && plants < counts.plants / 2 && plants > 1000, "the card keeps the plants in sight and in reach, in the order they were given, and no others");
    Expect(seen.pixels > SIDE * SIDE / 8 && seen.red > 250 && !seen.green && seen.blue > 250, "they are in the picture, and hear of a baked shadow");

    lawn.Show();
    Expect(lawn.m_grass.Counts().cullings == counts.cullings && Look(test).pixels == seen.pixels, "the same view does not choose again, and shows the same");

    for (GrassChunkDrawn& chunk : lawn.m_shown) {
        chunk.density = 64;
    }

    lawn.Show();
    uint32_t few = 0;
    const bool fewRight = HasRightPlants(lawn, 64, few);
    Expect(fewRight && lawn.m_grass.Counts().cullings == counts.cullings + 1 && few < plants / 3, "a lower density draws the first plants alone");

    for (GrassChunkDrawn& chunk : lawn.m_shown) {
        chunk.density = Modern::GRASS_FULL_DENSITY;
    }

    lawn.Look({ Lawn::EYE.x - 20.0f, Lawn::EYE.y + 9.0f, Lawn::EYE.z + 1.0f });
    lawn.Show();
    Expect(HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants), "so does an eye that moved");

    // One goes and comes again, elsewhere on the card.
    lawn.m_grass.RemoveChunk(lawn.m_chunks[2].number);
    lawn.m_chunks.erase(lawn.m_chunks.begin() + 2);
    lawn.m_shown.erase(lawn.m_shown.begin() + 2);
    const bool added = lawn.AddChunk(2);
    lawn.Show();
    Expect(added && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants) && lawn.m_grass.Counts().chunks == lawn.m_chunks.size(), "a chunk that went and another one are right in the next view");

    lawn.m_hasPicture = { false, false, true };
    lawn.Show();
    const uint32_t alone = Look(test).pixels;
    lawn.m_hasPicture = { false, false, false };
    lawn.Show();
    Expect(alone && !Look(test).pixels && !lawn.m_grass.Counts().draws, "a plant whose picture is on its way is left out, and the others are drawn");
    lawn.m_hasPicture = { true, true, true };

    lawn.Look({ Lawn::EYE.x + 5000.0f, Lawn::EYE.y, Lawn::EYE.z });
    lawn.Show();
    Expect(HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants) && !plants && !Look(test).pixels, "from afar there is none");
    Expect(s_logLines == lines, "the card has nothing to say to it");
}

/// The record of each draw: with pictures of their own, all models together show at each pixel what one of them shows there alone.
void CheckRecords(Test& test, const Files& files) {
    Lawn lawn(test, MakePrograms(files));
    lawn.m_isColoured = true;
    lawn.WaitForPrograms();
    lawn.AddAll();
    std::array<std::vector<uint8_t>, Lawn::MODELS + 1> pictures;

    for (uint32_t shown = 0; shown <= Lawn::MODELS; shown++) {
        for (uint32_t model = 0; model < Lawn::MODELS; model++) {
            lawn.m_hasPicture[model] = shown == model || shown == Lawn::MODELS;
        }

        lawn.Show();

        for (uint32_t i = 0; i < SIDE * SIDE; i++) {
            pictures[shown].push_back(test.Pixel(i % SIDE, i / SIDE)[2]);
        }
    }

    std::array<uint32_t, Lawn::MODELS> pixels = {};
    uint32_t wrong = 0;

    for (uint32_t i = 0; i < SIDE * SIDE; i++) {
        const uint8_t red = pictures[Lawn::MODELS][i];
        const auto model = std::ranges::find(Lawn::REDS, red);

        if (model != Lawn::REDS.end()) {
            pixels[model - Lawn::REDS.begin()]++;
            wrong += pictures[model - Lawn::REDS.begin()][i] != red;
        } else {
            wrong += red != 0;
        }
    }

    printf("  the models cover %u, %u and %u pixels\n", pixels[0], pixels[1], pixels[2]);
    Expect(!wrong && std::ranges::min(pixels) > 100, "each model is drawn with its own picture");
}

/// The places on the card are relative to an origin that moves with the eye.
void CheckOrigin(Test& test, const Files& files) {
    Lawn lawn(test, MakePrograms(files));
    lawn.WaitForPrograms();
    lawn.AddAll();
    lawn.m_settings.groundEffectDist = 400.0f;
    lawn.m_settings.groundEffectFade = 390.0f;
    uint32_t first = 0;
    uint32_t away = 0;
    uint32_t back = 0;
    const Modern::Vector3 before = lawn.m_origin;
    const bool isRight = lawn.Show() && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, first);
    lawn.Look({ Lawn::EYE.x - 240.0f, Lawn::EYE.y, Lawn::EYE.z });
    const Modern::Vector3 after = lawn.m_origin;
    const bool isFarRight = lawn.Show() && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, away) && Look(test).pixels;
    lawn.Look(Lawn::EYE);
    const bool isBackRight = lawn.Show() && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, back);
    Expect(before.x != after.x && after.x == lawn.m_origin.x && isRight && isFarRight && isBackRight && first && away && first == back, "plants in sight stay where they are as the origin of the places moves");
}

void CheckMadeAgain(Test& test, const Files& files) {
    Lawn lawn(test, MakePrograms(files));
    lawn.WaitForPrograms();
    lawn.AddAll();
    lawn.Show();
    const uint32_t pixels = Look(test).pixels;
    const uint64_t number = lawn.m_grass.MemoryNumber();
    lawn.m_grass.Clear();
    const bool isCleared = !lawn.m_grass.Counts().bytes && lawn.m_grass.MemoryNumber() != number;
    test.frames.Finish();
    lawn.m_grass.Destroy();
    lawn.m_grass.Create(test.context, test.frames, test.bindless, test.pipelines, lawn.m_programs);
    lawn.m_chunks.clear();
    lawn.m_shown.clear();
    uint32_t plants = 0;
    const bool isReady = lawn.WaitForPrograms() && lawn.AddAll() && lawn.Show();
    Expect(isCleared && isReady && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants) && Look(test).pixels == pixels && lawn.m_grass.MemoryNumber() != number, "destroyed and made again they are the same");
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/// A card that has no memory for a while, for one thing after the other.
void CheckRefusals(Test& test, const Files& files) {
    std::string refused;
    test.context.m_refuses = [&refused](const char* name) { return name && refused == name; };

    for (const char* const name : { "Grass vertices", "Grass indices", "Grass plants", "Grass choice", "Grass in sight", "Grass draws", "Grass pixel records", "Grass vertex records" }) {
        Lawn lawn(test, MakePrograms(files));
        lawn.WaitForPrograms();
        refused = name;
        bool isAdded = lawn.AddModels();
        bool isFull = !isAdded && lawn.m_grass.IsFull();
        isAdded = isAdded && lawn.AddChunk(0);
        isFull |= !isAdded && lawn.m_grass.IsFull();
        const bool isDrawn = isAdded && lawn.Prepare();
        isFull |= isAdded && !isDrawn && lawn.m_grass.IsFull();
        test.frames.Submit();
        refused.clear();
        lawn.m_grass.Clear();
        lawn.m_chunks.clear();
        lawn.m_shown.clear();
        uint32_t plants = 0;
        printf("  without %s\n", name);
        Expect(isFull && !isDrawn, "the caller hears that there is no room");
        Expect(lawn.AddAll() && !lawn.m_grass.IsFull() && lawn.Show() && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants), "and all is right once there is");
    }

    test.context.m_refuses = nullptr;
}
#endif

/// The distance along the view the prepass left, once the plants were drawn over it: theirs where one is seen, and as it was beside them.
void CheckDepth(Test& test, const Files& files) {
    constexpr float BEHIND = 100.0f;
    const uint32_t lines = s_logLines;
    const std::shared_ptr<TranslatedPrograms> programs = MakePrograms(files);
    Lawn lawn(test, programs);
    ScreenPasses passes;
    passes.Create(test.context, test.frames, test.bindless, test.pipelines, programs);
    Modern::PassSettings settings;
    settings.ssao = 0;
    settings.shadowMaps = 0;
    settings.localLights = false;
    settings.depthReadLater = true;
    const bool hasPasses = passes.Prepare(settings, SIDE, SIDE, VK_SAMPLE_COUNT_1_BIT);
    Expect(hasPasses, "a prepass for what reads its depth later alone");

    if (!hasPasses) {
        passes.Destroy();
        return;
    }

    lawn.m_depthFormat = passes.LinearDepth().format;
    lawn.AddAll();
    const Clock::time_point start = Clock::now();

    while (!(lawn.Prepare() && lawn.m_grass.WritesDepth()) && MillisecondsSince(start) < 20000.0) {
        lawn.m_grass.HasPrograms(lawn.m_settings, { test.desc.colorFormat, test.desc.depthFormat, test.depth.samples });
        test.frames.Submit();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    Expect(lawn.m_grass.WritesDepth(), "the plants are drawn with a second target");
    const auto target = [](VkImageView view, VkImageLayout layout, VkAttachmentLoadOp load) {
        VkRenderingAttachmentInfo info = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        info.imageView = view;
        info.imageLayout = layout;
        info.loadOp = load;
        info.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        return info;
    };
    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea.extent = { SIDE, SIDE };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 2;

    // A wall behind all of them stands for what the prepass draws.
    const VkCommandBuffer commands = test.frames.Commands();
    passes.PrepassBecomesTarget(commands, false);
    VkRenderingAttachmentInfo colours[2] = { target(passes.LinearDepth().targetViews[0], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_CLEAR),
        target(passes.Normals().targetViews[0], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_CLEAR) };
    colours[0].clearValue.color.float32[0] = BEHIND;
    rendering.pColorAttachments = colours;
    vkCmdBeginRendering(commands, &rendering);
    vkCmdEndRendering(commands);
    passes.PrepassBecomesRead(commands);

    // The states of a pass, and both targets cleared.
    test.BeginPass();
    vkCmdEndRendering(commands);

    if (lawn.m_grass.WritesDepth()) {
        passes.DepthBecomesTarget(commands);
        colours[0] = target(test.color.targetViews[0], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_LOAD);
        colours[1] = target(passes.LinearDepth().targetViews[0], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_LOAD);
        const VkRenderingAttachmentInfo depth = target(test.depth.targetViews[0], VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_ATTACHMENT_LOAD_OP_LOAD);
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(commands, &rendering);
        lawn.DrawIn(commands);
        passes.DepthBecomesRead(commands);
    } else {
        test.BeginPass();
        lawn.DrawIn(commands);
    }

    // The colours are kept in a picture of their own by the first reading.
    test.ReadBack();
    std::vector<bool> isPlant;

    for (uint32_t i = 0; i < SIDE * SIDE; i++) {
        isPlant.push_back(test.Pixel(i % SIDE, i / SIDE)[2] != 0);
    }

    PipelineDesc desc;
    desc.vertex = test.pipelines.GetProgram(Shaders::LayerVs, sizeof(Shaders::LayerVs), "LayerVs", nullptr, 0);
    desc.pixel = test.pipelines.GetProgram(Shaders::ReadDepthPs, sizeof(Shaders::ReadDepthPs), "ReadDepthPs", nullptr, 0);
    desc.colorFormat = test.desc.colorFormat;
    desc.depthFormat = test.desc.depthFormat;
    const VkPipeline reader = test.pipelines.Get(desc);
    const VkCommandBuffer reading = test.BeginPass();
    vkCmdSetPrimitiveTopology(reading, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdBindPipeline(reading, VK_PIPELINE_BIND_POINT_GRAPHICS, reader);
    vkCmdDraw(reading, 3, 1, 0, passes.ViewDepthSlot());
    vkCmdEndRendering(reading);
    test.ReadBack();
    const auto yards = [](uint8_t red) { return static_cast<float>(red) / 255.0f * 128.0f; };
    uint32_t plants = 0;
    uint32_t wrong = 0;
    float nearest = BEHIND;
    float farthest = 0.0f;

    for (uint32_t i = 0; i < SIDE * SIDE; i++) {
        const float away = yards(test.Pixel(i % SIDE, i / SIDE)[2]);

        if (isPlant[i]) {
            plants++;
            nearest = std::min(nearest, away);
            farthest = std::max(farthest, away);
            wrong += away > 70.0f;
        } else {
            wrong += std::fabs(away - BEHIND) > 0.5f;
        }
    }

    printf("  %u pixels of plants, from %.1f to %.1f yards\n", plants, nearest, farthest);
    Expect(plants > 100 && plants < SIDE * SIDE - 100 && !wrong && nearest < 10.0f && farthest > 30.0f, "under a plant the depth is that of the plant, beside it what the prepass left");
    Expect(s_logLines == lines, "the card has nothing to say to it");
    test.frames.Finish();
    passes.Destroy();
}

void CheckMemory(Test& test, const Files& files) {
    Lawn lawn(test, MakePrograms(files));
    lawn.WaitForPrograms();
    lawn.AddAll();
    lawn.Show();
    const Clock::time_point now = Clock::now();
    const uint64_t number = lawn.m_grass.MemoryNumber();
    lawn.m_grass.Update(now);
    lawn.m_grass.Update(now + std::chrono::seconds(1));
    const bool kept = lawn.m_grass.Counts().bytes && lawn.m_grass.MemoryNumber() == number;
    lawn.m_grass.Update(now + std::chrono::seconds(30));
    const GrassCounts gone = lawn.m_grass.Counts();
    Expect(kept && !gone.bytes && !gone.chunks && !gone.models && lawn.m_grass.MemoryNumber() != number, "after some seconds without plants all memory goes, and the caller sees it");
    test.frames.Submit();
    lawn.m_chunks.clear();
    lawn.m_shown.clear();
    uint32_t plants = 0;
    Expect(lawn.AddAll() && lawn.Show() && HasRightPlants(lawn, Modern::GRASS_FULL_DENSITY, plants) && Look(test).pixels, "and all is right again once it is added again");
}

void CheckLampPicture(Test& test, const Files& files) {
    const uint32_t lines = s_logLines;
    Lawn lawn(test, MakePrograms(files));
    lawn.WaitForPrograms();
    lawn.AddAll();
    lawn.Show();
    const bool none = !Look(test).green && !lawn.m_grass.Counts().lampPictures;
    // Around the eye: in every cell.
    std::array<Modern::BuildingLamp, 2> lamps;
    lamps[0].start = lamps[1].start = 1.0f;
    lamps[0].end = lamps[1].end = 40.0f;
    lawn.m_picture.lamps = lamps;
    const bool drawn = lawn.Show();
    const Seen two = Look(test);
    lawn.Show();
    const GrassCounts same = lawn.m_grass.Counts();
    printf("  the light of two lamps %u of 255\n", two.green);
    Expect(none && drawn && two.green > 0 && same.lampGrounds == 1 && same.lampPictures == 1, "the lamps light the plants, and their picture is made once for the same view");
    lawn.m_picture.lamps = std::span(lamps).first(1);
    lawn.m_lampStamp++;
    lawn.Show();
    const Seen one = Look(test);
    const GrassCounts changed = lawn.m_grass.Counts();
    Expect(one.green > 0 && one.green < two.green && changed.lampGrounds == 1 && changed.lampPictures == 2, "a lamp that goes makes its second step again alone");
    lawn.m_grass.RemoveChunk(lawn.m_chunks.back().number);
    lawn.m_chunks.pop_back();
    lawn.m_shown.pop_back();
    lawn.Show();
    Expect(lawn.m_grass.Counts().lampGrounds == 2, "ground that goes makes both again");
    lawn.m_settings.lamps = false;
    lawn.Show();
    Expect(!Look(test).green, "without lamps in the settings the plants take none");
    Expect(s_logLines == lines, "the card has nothing to say to the picture of the lamps");
}

void CheckFolder(Test& test, const fs::path& folder) {
    Files files;

    for (const auto& [name, source] : Sources()) {
        files[name] = ModernProgramsTest::ReadFile(folder / name);

        if (files[name].empty()) {
            printf("skipped: the plants with the programs of a player, %s is not in the folder\n", name.c_str());
            return;
        }
    }

    const uint32_t lines = s_logLines;
    const std::shared_ptr<TranslatedPrograms> programs = MakePrograms(files);
    Seen plain;
    Seen lit;
    Seen sunny;
    Seen shaded;
    bool isReady = true;

    for (const bool bakedShadow : { false, true }) {
        Lawn lawn(test, programs);
        lawn.m_bakedShadow = bakedShadow;
        isReady &= lawn.WaitForPrograms() && lawn.AddAll();
        lawn.Show();
        plain = bakedShadow ? plain : Look(test);
        Modern::BuildingLamp lamp;
        lamp.place = { 6.0f, 0.0f, 1.0f };
        lamp.colour = { 0.5f, 0.5f, 0.5f };
        lamp.start = 2.0f;
        lamp.end = 12.0f;
        lawn.m_picture.lamps = std::span(&lamp, 1);
        lawn.Show();
        lit = bakedShadow ? lit : Look(test);
        lawn.m_picture.lamps = {};
        lawn.m_picture.frame.frame.light.sunDirection = { 0.0f, 0.0f, -1.0f };
        lawn.m_picture.frame.frame.light.sunColour = { 0.4f, 0.4f, 0.4f };
        lawn.Show();
        (bakedShadow ? shaded : sunny) = Look(test);
    }

    Lawn red(test, programs);
    red.m_colour = { 254, 60, 0 };
    isReady &= red.WaitForPrograms() && red.AddAll();
    red.Show();
    const Seen tinted = Look(test);
    printf("  on ground of a colour %u %u %u, on plain ground %u %u %u\n", tinted.red, tinted.green, tinted.blue, plain.red, plain.green, plain.blue);
    Expect(tinted.red > plain.red && tinted.green < plain.green && tinted.blue < tinted.green, "they take the colour of the ground");
    printf("  a lawn of %u pixels: red %u, with a lamp %u, in the sun %u, in a baked shadow %u\n", plain.pixels, plain.red, lit.red, sunny.red, shaded.red);
    Expect(isReady && plain.pixels > SIDE * SIDE / 8 && plain.red > 10, "the programs of the player draw the plants");
    Expect(lit.red > plain.red, "a lamp lights them");
    Expect(sunny.red > plain.red + 10 && shaded.red + 10 < sunny.red, "the sun lights them, but not in a baked shadow");
    Expect(s_logLines == lines, "the card has nothing to say to them");
}

} // namespace

void CheckGrass(Test& test, const char* folder) {
    Files files;
    const bool isMade = MakeFiles(files);
    Expect(isMade, "the small programs of the plants are compiled");

    if (!isMade) {
        return;
    }

    CheckNothing(test);
    CheckChoice(test, files);
    CheckRecords(test, files);
    CheckOrigin(test, files);
    CheckMadeAgain(test, files);
    CheckDepth(test, files);
    CheckMemory(test, files);
#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckRefusals(test, files);
#endif
    CheckLampPicture(test, files);

    if (folder) {
        CheckFolder(test, folder);
    } else {
        printf("skipped: the plants with the programs of a player, without a folder of files on the command line\n");
    }
}
