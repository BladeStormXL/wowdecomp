// The pipelines of our world programs, asked for ahead or by a draw, and a picture the programs draw from the tables.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/models/ModelFormulas.h"
#include "tools/gx-vulkan-test/Test.h"

using namespace GxVk;

/**
 * The client's own has a table, in a file that needs all of the client. A vertex has its attributes in their order, without a
 * gap.
 */
uint32_t GxVertexAttribOffset(EGxVertexBufferFormat format, EGxVertexAttrib attribute) {
    // The attributes of each format, a bit each.
    static constexpr uint32_t ATTRIBUTES[GxVertexBufferFormats_Last] = { 0x1, 0x9, 0x19, 0x49, 0x59, 0xC9, 0xD9, 0x11, 0x51, 0xD1, 0x41, 0xC1, 0xCF, 0xF9 };
    static constexpr uint32_t BYTES[GxVAs_Last] = { 12, 4, 4, 12, 4, 4, 8, 8, 8, 8, 8, 8, 8, 8 };
    uint32_t offset = 0;

    for (uint32_t i = 0; i < static_cast<uint32_t>(attribute); i++) {
        offset += ATTRIBUTES[format] & (1u << i) ? BYTES[i] : 0;
    }

    return offset;
}

static WorldPipeline Building(EGxVertexBufferFormat vertices, EGxBlend blend) {
    WorldPipeline pipeline;
    pipeline.formula = GXVK_FORMULA_BUILDING_DIFFUSE;
    pipeline.vertices = vertices;
    pipeline.blend = blend;
    return pipeline;
}

/// Goes on with frames until a pipeline is ready, 5 seconds at most.
static bool Wait(WorldPipelines& pipelines, const WorldPipeline& pipeline, const TargetFormats& targets) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);

    while (!pipelines.Prepare(pipeline)) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }

        pipelines.Update(targets);
        std::this_thread::yield();
    }

    return true;
}

static void CheckPreparation(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    const TargetFormats smooth = { test.desc.colorFormat, test.desc.depthFormat, test.context.Samples(4) };
    const WorldPipeline opaque = Building(GxVBF_PNCT, GxBlend_Opaque);
    WorldPipelines pipelines;
    bool early = true;
    std::thread([&] { early = pipelines.Prepare(opaque); }).join();
    pipelines.Create(test.pipelines, test.makers);
    pipelines.Update(targets);
    Expect(!early && Wait(pipelines, opaque, targets), "a pipeline that was asked for before there is a device is made with it");
    const uint32_t created = test.pipelines.m_created;
    const VkPipeline made = pipelines.Get(opaque, targets);
    Expect(made && test.pipelines.m_created == created, "a draw takes it");
    WorldPipeline other = opaque;
    other.culling = 0;
    other.depthWrite = false;
    other.depthFunc = GxCmp_Equal;
    Expect(pipelines.Get(other, targets) == made && test.pipelines.m_created == created, "what is dynamic is the same one");
    const VkPipeline tests = pipelines.Get(Building(GxVBF_PNCT, GxBlend_AlphaKey), targets);
    Expect(tests && tests != made, "one that tests the alpha is another");
    WorldPipeline shadowed = opaque;
    shadowed.shadow = true;
    const VkPipeline looks = pipelines.Get(shadowed, targets);
    Expect(looks && looks != made, "one that looks for shadows is another");

    // Two threads ask for all of them while the frames go on and draw some.
    static constexpr uint32_t BLENDS = GxBlends_Last;
    static constexpr uint32_t PIPELINES = static_cast<uint32_t>(GxVertexBufferFormats_Last) * BLENDS;
    std::atomic<uint32_t> asking = 2;
    std::vector<std::thread> threads;

    for (uint32_t i = 0; i < 2; i++) {
        threads.emplace_back([&] {
            for (uint32_t vertices = 0; vertices < GxVertexBufferFormats_Last; vertices++) {
                for (uint32_t blend = 0; blend < GxBlends_Last; blend++) {
                    pipelines.Prepare(Building(static_cast<EGxVertexBufferFormat>(vertices), static_cast<EGxBlend>(blend)));
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            asking--;
        });
    }

    bool drawn = true;
    uint32_t frame = 0;

    for (; asking || frame < PIPELINES; frame++) {
        pipelines.Update(targets);
        const uint32_t number = frame * 37 % PIPELINES;
        drawn &= pipelines.Get(Building(static_cast<EGxVertexBufferFormat>(number / BLENDS), static_cast<EGxBlend>(number % BLENDS)), targets) != VK_NULL_HANDLE;
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    Expect(drawn, "threads ask for pipelines while draws need them");
    const VkPipeline smoothed = pipelines.Get(opaque, smooth);
    Expect(smoothed && smoothed != made, "another target has another pipeline");

    // The player changes the number of samples: what is known is made again.
    pipelines.Update(smooth);
    const WorldPipeline added = Building(GxVBF_PCT, GxBlend_Add);
    Expect(Wait(pipelines, added, smooth), "a new back buffer has all of them made again");
    WorldPipeline unknown = opaque;
    unknown.formula = GXVK_FORMULAS;
    Expect(pipelines.Prepare(unknown) && !pipelines.Get(unknown, smooth), "a formula there is not draws nothing");
    // With the thread at work.
    pipelines.Destroy();
}

static WorldPipeline NewerBuilding(uint32_t formula) {
    WorldPipeline pipeline = Building(GxVBF_PNC2T2, GxBlend_Opaque);
    pipeline.formula = formula;
    return pipeline;
}

/// Goes on with frames whose draws do not wait, until one has an answer, 5 seconds at most.
static std::optional<VkPipeline> DrawUntilReady(WorldPipelines& pipelines, const WorldPipeline& pipeline, const TargetFormats& targets) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    std::optional<VkPipeline> answer = pipelines.TryGet(pipeline, targets);

    while (!answer && std::chrono::steady_clock::now() < end) {
        pipelines.Update(targets);
        std::this_thread::yield();
        answer = pipelines.TryGet(pipeline, targets);
    }

    return answer;
}

/** A draw that has something else to draw with does not wait for its pipeline. */
static void CheckNoWait(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    const TargetFormats smooth = { test.desc.colorFormat, test.desc.depthFormat, test.context.Samples(4) };
    const WorldPipeline wanted = NewerBuilding(GXVK_FORMULA_BUILDING_LAYERS_REFLECTION);
    WorldPipelines pipelines;
    pipelines.Create(test.pipelines, test.makers);
    pipelines.Update(targets);
    const uint32_t created = test.pipelines.m_created;
    Expect(!pipelines.TryGet(wanted, targets) && !pipelines.TryGet(wanted, targets) && test.pipelines.m_created == created, "a pipeline nobody asked for is not ready, and the draw does not make it");
    const std::optional<VkPipeline> made = DrawUntilReady(pipelines, wanted, targets);
    Expect(made && *made && *made == pipelines.Get(wanted, targets) && test.pipelines.m_created == created + 1, "it is made once for the draws that go on");
    Expect(!pipelines.TryGet(wanted, smooth), "for another target it is not ready");
    const std::optional<VkPipeline> smoothed = DrawUntilReady(pipelines, wanted, smooth);
    Expect(smoothed && *smoothed && *smoothed != *made, "and is made for that one too");
    const std::optional<VkPipeline> unknown = pipelines.TryGet(NewerBuilding(GXVK_FORMULAS), targets);
    Expect(unknown && !*unknown, "one without a program is refused at once");

#ifdef WOWDECOMP_DEBUG_FEATURES
    const WorldPipeline refused = NewerBuilding(GXVK_FORMULA_BUILDING_BAKED);
    _putenv_s("WOW_VK_REFUSE_BUILDINGS", std::to_string(GXVK_FORMULA_BUILDING_BAKED).c_str());
    const std::optional<VkPipeline> answer = DrawUntilReady(pipelines, refused, targets);
    _putenv_s("WOW_VK_REFUSE_BUILDINGS", "");
    pipelines.Update(targets);
    const std::optional<VkPipeline> again = pipelines.TryGet(refused, targets);
    Expect(answer && !*answer && again && !*again && pipelines.Prepare(refused), "one the card refuses is refused for good, and nobody waits for it");

    using Clock = std::chrono::steady_clock;
    _putenv_s("WOW_VK_SLOW_BUILDINGS", "60000");
    const WorldPipeline slow = NewerBuilding(GXVK_FORMULA_BUILDING_REFLECTION);
    const Clock::time_point start = Clock::now();
    bool early = pipelines.TryGet(slow, targets).has_value();

    for (uint32_t i = 0; i < 100; i++) {
        pipelines.Update(targets);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        early |= pipelines.TryGet(slow, targets).has_value();
    }

    const bool plain = pipelines.Get(NewerBuilding(GXVK_FORMULA_BUILDING_ONE_LAYER), targets) != VK_NULL_HANDLE;
    // A slow one leaves its thread busy: what is asked later needs another, which a small processor does not give.
    _putenv_s("WOW_VK_SLOW_BUILDINGS", "");
    const bool threads = std::thread::hardware_concurrency() >= 8;
    const std::optional<VkPipeline> later = threads ? DrawUntilReady(pipelines, NewerBuilding(GXVK_FORMULA_BUILDING_GLOW), targets) : std::nullopt;
    Expect(!threads || (later && *later && !pipelines.TryGet(slow, targets)), "one asked while another is slow does not wait for it");
    pipelines.Destroy();
    Expect(!early && plain && Clock::now() - start < std::chrono::seconds(20), "while one is slow the frames go on, the plain one is there, and the end does not wait for it");

    // The plain one may be slow too, or refused.
    _putenv_s("WOW_VK_SLOW_BUILDINGS", "60000,plain");
    pipelines.Create(test.pipelines, test.makers);
    pipelines.Update(smooth);
    const WorldPipeline plainer = NewerBuilding(GXVK_FORMULA_BUILDING_ONE_LAYER);
    const Clock::time_point second = Clock::now();
    early = pipelines.TryGet(plainer, smooth).has_value();

    for (uint32_t i = 0; i < 20; i++) {
        pipelines.Update(smooth);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        early |= pipelines.TryGet(plainer, smooth).has_value();
    }

    pipelines.Destroy();
    _putenv_s("WOW_VK_SLOW_BUILDINGS", "");
    Expect(!early && Clock::now() - second < std::chrono::seconds(20), "nor do they wait for the plain one");
#endif

    pipelines.Destroy();
}

/** What is made ahead follows the back buffer, and those that stand in for others are there before the next frame. */
static void CheckBackBuffers(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    const TargetFormats smooth = { test.desc.colorFormat, test.desc.depthFormat, test.context.Samples(4) };
    WorldPipelines pipelines;
    pipelines.Create(test.pipelines, test.makers);
    pipelines.Update(targets);

    // Enough of them for the first ones not to be the last.
    std::vector<WorldPipeline> many;

    for (uint32_t i = 0; i < static_cast<uint32_t>(GxVertexBufferFormats_Last) * GxBlends_Last; i++) {
        many.push_back(Building(static_cast<EGxVertexBufferFormat>(i / GxBlends_Last), static_cast<EGxBlend>(i % GxBlends_Last)));
        many.back().formula = GXVK_FORMULA_BUILDING_TWO_LAYERS;
        pipelines.Prepare(many.back());
    }

    const WorldPipeline plain = NewerBuilding(GXVK_FORMULA_BUILDING_ONE_LAYER);
    pipelines.Prepare(plain, true);
    const uint32_t created = test.pipelines.m_created;
    pipelines.Update(targets);
    pipelines.Update(smooth);
    pipelines.FinishStandIns();
    const std::optional<VkPipeline> smoothed = pipelines.TryGet(plain, smooth);
    Expect(smoothed && *smoothed, "with a new back buffer the one that stands in for others is ready at once");
    const auto all = [&](const TargetFormats& backBuffer) {
        return std::ranges::all_of(many, [&](const WorldPipeline& pipeline) { return Wait(pipelines, pipeline, backBuffer); });
    };
    const uint32_t count = static_cast<uint32_t>(many.size());
    const bool made = all(smooth);
    Expect(made && test.pipelines.m_created - created < 2 * count, "those that were not yet made for the former one are not made");
    pipelines.Update(targets);
    pipelines.FinishStandIns();
    const std::optional<VkPipeline> again = pipelines.TryGet(plain, targets);
    Expect(again && *again && *again != *smoothed && all(targets) && test.pipelines.m_created - created >= 2 * count, "and are once it comes back");
    pipelines.Destroy();
}

struct Vertex {
    float position[3];
    float normal[3];
    uint8_t color[4];
    float texcoord[2];
};

static_assert(sizeof(Vertex) == 36);

static void SetPlace(ObjectGpu& object, float x) {
    object.toWorld[0] = object.toWorld[5] = object.toWorld[10] = object.scale = 1.0f;
    object.toWorld[3] = x;
    object.color = UINT32_MAX;
}

/// The same squares for every check: the colour is (0.4, 0.2, 0.1), with an alpha of 0.8.
static constexpr uint32_t RED = 102;
static constexpr uint32_t GREEN = 51;
static constexpr uint32_t BLUE = 26;
static constexpr uint32_t ALPHA = 204;

/// The weights of the layers of these vertices, red first: the fourth layer has the rest, and the tint nothing.
static constexpr uint32_t LAYER_WEIGHTS[3] = { 102, 51, 0 };

/// Draws a square for each instance, in one draw, and waits for the picture.
static void DrawSquares(Test& test, WorldTables& tables, WorldPipelines& pipelines, const WorldPipeline& pipeline, std::span<const InstanceGpu> instances) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    ViewGpu view = {};
    view.viewProjection[0] = view.viewProjection[5] = view.viewProjection[10] = view.viewProjection[15] = 1.0f;
    view.toView[0] = view.toView[5] = view.toView[10] = 1.0f;

    // In memory blue comes first.
    const Vertex square[4] = {
        { { 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { BLUE, GREEN, RED, ALPHA }, { 0.0f, 0.0f } },
        { { 0.5f, 0.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { BLUE, GREEN, RED, ALPHA }, { 1.0f, 0.0f } },
        { { 0.0f, 1.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { BLUE, GREEN, RED, ALPHA }, { 0.0f, 1.0f } },
        { { 0.5f, 1.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { BLUE, GREEN, RED, ALPHA }, { 1.0f, 1.0f } },
    };
    const uint16_t order[6] = { 0, 1, 2, 2, 1, 3 };
    const Slice vertices = test.frames.Upload(sizeof(square), sizeof(Vertex));
    const Slice indices = test.frames.Upload(sizeof(order), sizeof(uint16_t));
    memcpy(vertices.data, square, sizeof(square));
    memcpy(indices.data, order, sizeof(order));

    BuildingLayersVertex layers[4];
    std::fill(std::begin(layers), std::end(layers), BuildingLayersVertex{ {}, CImVector(LAYER_WEIGHTS[2], LAYER_WEIGHTS[1], LAYER_WEIGHTS[0], 0) });
    const Slice secondStream = test.frames.Upload(sizeof(layers), sizeof(BuildingLayersVertex));
    memcpy(secondStream.data, layers, sizeof(layers));

    const uint32_t firstInstance = tables.AddInstances(instances);
    WorldPush push = {};
    push.view = tables.Resolve(tables.AddView(view));
    push.tables.address = tables.Root();
    const VkPipeline made = pipelines.Get(pipeline, targets);
    const VkCommandBuffer commands = test.BeginPass();
    const VkDeviceSize stride = sizeof(Vertex);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, made);
    vkCmdBindVertexBuffers2(commands, 0, 1, &vertices.buffer, &vertices.offset, nullptr, &stride);

    if (ReadsTwoStreams(pipeline.formula)) {
        const VkDeviceSize secondStride = sizeof(BuildingLayersVertex);
        vkCmdBindVertexBuffers2(commands, 1, 1, &secondStream.buffer, &secondStream.offset, nullptr, &secondStride);
    }

    vkCmdBindIndexBuffer(commands, indices.buffer, indices.offset, VK_INDEX_TYPE_UINT16);
    vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, offsetof(WorldPush, spare), &push);
    vkCmdDrawIndexed(commands, 6, static_cast<uint32_t>(instances.size()), 0, 0, tables.Resolve(firstInstance));
    vkCmdEndRendering(commands);
    test.ReadBack();
}

static void SetSamplers(Test& test, WorldTables& tables) {
    for (uint32_t kind = 0; kind < GXVK_SAMPLER_KINDS; kind++) {
        SamplerDesc sampler;
        sampler.compare = kind & GXVK_SAMPLER_COMPARE;
        sampler.mag = sampler.min = kind & GXVK_SAMPLER_NUMBERS ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        tables.SetSampler(kind, test.bindless.Sampler(sampler));
    }
}

static void SetColor(float3& color, float red, float green, float blue) {
    color[0] = red;
    color[1] = green;
    color[2] = blue;
}

static bool IsColor(const uint8_t* pixel, float red, float green, float blue) {
    const float colors[3] = { blue, green, red };
    bool is = true;

    for (uint32_t i = 0; i < 3; i++) {
        is &= abs(static_cast<int32_t>(pixel[i]) - static_cast<int32_t>(std::min(colors[i], 1.0f) * 255.0f + 0.5f)) <= 1;
    }

    return is;
}

static bool Shows(const Test& test, uint32_t column, float red, float green, float blue) {
    const uint8_t* pixel = test.Pixel(test.color.width * (2 * column + 1) / 8, test.color.height / 4);
    const bool shows = IsColor(pixel, red, green, blue);

    if (!shows) {
        printf("  column %u (B, G, R) %u %u %u, not %.0f %.0f %.0f\n", column, pixel[0], pixel[1], pixel[2], blue * 255.0f, green * 255.0f, red * 255.0f);
    }

    return shows;
}

/**
 * Four squares side by side in the upper half: one draw of four instances, each with a light setting or a material of its own.
 */
static void CheckPicture(Test& test) {
    WorldTables tables;
    WorldPipelines pipelines;
    tables.Create(test.context, test.frames);
    pipelines.Create(test.pipelines, test.makers);
    SetSamplers(test, tables);

    ObjectGpu objects[4] = {};
    InstanceGpu instances[4] = {};
    const uint32_t firstObject = [&] {
        for (uint32_t i = 0; i < 4; i++) {
            SetPlace(objects[i], -1.0f + 0.5f * i);
        }

        return tables.AddObjects(objects);
    }();

    // Its vertex colour alone, without fog.
    LightGpu none = {};
    none.rule = GXVK_LIGHT_NONE;
    none.fogOffset = 1.0f;
    none.fogDensity = 1.0f;
    // The sun in its face and some ambient light, half in a red fog.
    LightGpu sun = {};
    sun.rule = GXVK_LIGHT_TINTED;
    sun.sunDirection[2] = 1.0f;
    SetColor(sun.sunColor, 0.5f, 0.5f, 0.5f);
    SetColor(sun.ambient, 0.25f, 0.25f, 0.25f);
    sun.fogOffset = 0.5f;
    sun.fogDensity = 1.0f;
    sun.fogColor[0] = 1.0f;
    // Two local lights, so far that their light is the same everywhere; one is behind.
    LightGpu lamps = none;
    lamps.rule = GXVK_LIGHT_ADDED;
    LocalLightGpu locals[2] = {};
    locals[0].position[2] = -1000.0f;
    SetColor(locals[0].color, 0.8f, 0.4f, 0.0f);
    locals[0].attenuation[0] = 1.0f;
    locals[0].attenuation[1] = 0.001f;
    locals[1] = locals[0];
    locals[1].position[2] = 1000.0f;

    const uint32_t lights[4] = { tables.AddLight(none, {}), tables.AddLight(sun, {}), tables.AddLight(lamps, locals), tables.AddLight(none, {}) };
    MaterialGpu material = {};
    const uint32_t shown = tables.CreateMaterial(material);
    material.alphaTest = 224.0f / 255.0f;
    const uint32_t hidden = tables.CreateMaterial(material);
    C4Vector given;
    given.x = 0.1f;
    given.y = given.z = given.w = 0.0f;

    for (uint32_t i = 0; i < 4; i++) {
        instances[i] = { firstObject + i, lights[i], i == 3 ? hidden : shown, i == 1 ? tables.AddParameters({ &given, 1 }) : 0 };
    }

    // It tests the alpha and does not blend.
    DrawSquares(test, tables, pipelines, Building(GxVBF_PNCT, GxBlend_AlphaKey), instances);

    static constexpr float HALF = 127.0f / 255.0f;
    Expect(Shows(test, 0, 0.8f, 0.4f, 26 * 2 / 255.0f), "a surface without light shows its vertex colour, twice");
    Expect(Shows(test, 1, 0.5f + 0.5f * 2 * (0.3f + 0.1f), 0.5f * 0.3f, 0.5f * 0.15f * 26 / 25.5f), "one in the sun its light and its own, in the fog");
    Expect(Shows(test, 2, 2 * (0.4f + HALF * 0.4f), 2 * (0.2f + HALF * 0.2f), 26 * 2 / 255.0f), "one near a lamp adds the light of the lamp in front of it");
    Expect(Shows(test, 3, 0.0f, 0.0f, 1.0f), "one whose alpha is under the test is not drawn");
    const uint8_t* below = test.Pixel(test.color.width / 8, test.color.height * 3 / 4);
    Expect(below[0] == 255 && below[2] == 0, "up is up");
    pipelines.Destroy();
    tables.Destroy();
}

/// The maps of CheckInstances: each holds one depth.
enum MAP {
    MAP_NONE,
    /// Compared by the hardware.
    MAP_NEAREST,
    MAP_MIDDLE,
    MAP_FARTHEST,
    /// Compared by the program.
    MAP_DISTANCE,
    /// A depth texture that has no image.
    MAP_MISSING,
    MAPS,
};

static constexpr float MAP_DEPTHS[MAPS] = { 0.0f, 0.25f, 0.5f, 0.75f, 0.35f, 0.0f };

/** A square of CheckInstances, and what it has to look like. */
struct Square {
    const char* name;
    /// GXVK_SHADOW_*.
    uint32_t rule;
    MAP maps[4];
    float depth;
    /// What is left of the light.
    float light;
    uint32_t lightRule = GXVK_LIGHT_NONE;
    /// Red, green, blue and the opacity.
    uint8_t tint[4] = { 255, 255, 255, 255 };
    /// The alpha a pixel needs, in 8 bits.
    float alphaTest = 0.0f;
    uint32_t flags = 0;
    bool drawn = true;
};

/// To read the map of another square instead of its own changes each of those with a shadow.
static constexpr Square SQUARES[] = {
    { "without a shadow", 0, {}, 0.0f, 1.0f },
    { "in the shadow of its near map", GXVK_SHADOW_NEAR, { MAP_NEAREST }, 0.3f, 0.7f },
    { "in the light of its near map", GXVK_SHADOW_NEAR, { MAP_FARTHEST }, 0.6f, 1.0f },
    { "in the shadow of a band", GXVK_SHADOW_BANDS, { MAP_FARTHEST, MAP_MIDDLE, MAP_FARTHEST, MAP_FARTHEST }, 0.6f, 0.7f },
    { "in the light of its distances", GXVK_SHADOW_NEAR, { MAP_DISTANCE }, 0.3f, 1.0f },
    { "in the shadow of its distances", GXVK_SHADOW_NEAR, { MAP_DISTANCE }, 0.4f, 0.7f },
    { "in the light of bands drawn each frame", GXVK_SHADOW_DYNAMIC_BANDS, { MAP_MIDDLE, MAP_FARTHEST, MAP_NEAREST, MAP_NEAREST }, 0.45f, 1.0f },
    { "whose map has no image", GXVK_SHADOW_NEAR, { MAP_MISSING }, 0.6f, 1.0f },
    { "with a little less alpha than its limit, which is cut to 8 bits", 0, {}, 0.0f, 1.0f, .alphaTest = ALPHA + 0.3f },
    { "with the same alpha where there is a shadow", GXVK_SHADOW_NEAR, { MAP_FARTHEST }, 0.6f, 1.0f, .alphaTest = ALPHA + 0.3f, .drawn = false },
    { "with a tint", 0, {}, 0.0f, 1.0f, .tint = { 200, 100, 150, 255 } },
    { "with a tint, in some light and a shadow", GXVK_SHADOW_NEAR, { MAP_NEAREST }, 0.3f, 0.7f * 0.75f, .lightRule = GXVK_LIGHT_TINTED, .tint = { 90, 180, 240, 255 } },
    { "faded under its limit", 0, {}, 0.0f, 1.0f, .tint = { 255, 255, 255, 100 }, .alphaTest = 90.0f, .drawn = false },
    { "faded with its limit", 0, {}, 0.0f, 1.0f, .tint = { 255, 255, 255, 100 }, .alphaTest = 90.0f, .flags = GXVK_MATERIAL_CUTOUT },
};

/**
 * Many small squares, in one draw, each with a shadow, a tint and a limit that its neighbours have not. They are so small that
 * the GPU works on several at once: what is not said to differ among its pixels shows.
 */
static void CheckInstances(Test& test) {
    static constexpr uint32_t COLUMNS = 80;
    static constexpr uint32_t ROWS = 60;
    static constexpr uint32_t KINDS = std::size(SQUARES);
    test.MakeTargets(480, 360);
    WorldTables tables;
    WorldPipelines pipelines;
    tables.Create(test.context, test.frames);
    pipelines.Create(test.pipelines, test.makers);
    SetSamplers(test, tables);

    Image images[MAPS];
    uint32_t slots[MAPS] = {};
    uint32_t words[MAPS] = {};
    const VkCommandBuffer commands = test.frames.Commands();

    for (uint32_t i = MAP_NEAREST; i < MAPS; i++) {
        const uint32_t number = tables.CreateTexture();
        words[i] = number | (i == MAP_DISTANCE ? GXVK_SAMPLER_NUMBERS : GXVK_SAMPLER_COMPARE) << GXVK_TEXTURE_SAMPLER_SHIFT;

        if (i == MAP_MISSING) {
            continue;
        }

        ImageDesc desc;
        desc.width = desc.height = 4;
        desc.format = i == MAP_DISTANCE ? VK_FORMAT_R32_SFLOAT : test.context.m_depthFormat;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = "Shadow map";
        Image& image = images[i];
        image = test.context.CreateImage(desc);
        const VkImageSubresourceRange range = { image.aspect, 0, 1, 0, 1 };
        Transition(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

        if (i == MAP_DISTANCE) {
            const VkClearColorValue value = { { MAP_DEPTHS[i] } };
            vkCmdClearColorImage(commands, image.handle, image.layout, &value, 1, &range);
        } else {
            const VkClearDepthStencilValue value = { MAP_DEPTHS[i], 0 };
            vkCmdClearDepthStencilImage(commands, image.handle, image.layout, &value, 1, &range);
        }

        Transition(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        slots[i] = test.bindless.AddImage(image.view);
        tables.SetTexture(number, slots[i]);
    }

    uint32_t lights[KINDS];
    uint32_t materials[KINDS];

    for (uint32_t kind = 0; kind < KINDS; kind++) {
        const Square& square = SQUARES[kind];
        ShadowGpu shadow = {};
        shadow.rule = square.rule;
        shadow.mapDirection[2] = 1.0f;
        shadow.texelSize = 0.25f;

        for (uint32_t i = 0; i < 4; i++) {
            // In the middle of each map.
            shadow.toMap[i][11] = square.depth;
            shadow.maps[i] = words[square.maps[i]];
        }

        LightGpu light = {};
        light.rule = square.lightRule;
        SetColor(light.ambient, 0.75f, 0.75f, 0.75f);
        light.fogOffset = 1.0f;
        light.fogDensity = 1.0f;
        light.shadow = square.rule ? tables.AddShadow(shadow) : 0;
        lights[kind] = tables.AddLight(light, {});
        MaterialGpu material = {};
        material.alphaTest = square.alphaTest / 255.0f;
        material.flags = square.flags;
        materials[kind] = tables.CreateMaterial(material);
    }

    std::vector<ObjectGpu> objects(COLUMNS * ROWS);
    std::vector<InstanceGpu> instances(COLUMNS * ROWS);
    // Not a divisor of a row: those above and below are others too.
    const auto kindOf = [](uint32_t number) { return (number + number / COLUMNS * 5) % KINDS; };

    for (uint32_t i = 0; i < objects.size(); i++) {
        ObjectGpu& object = objects[i];
        const uint8_t (&tint)[4] = SQUARES[kindOf(i)].tint;
        object.toWorld[0] = 4.0f / COLUMNS;
        object.toWorld[5] = 2.0f / ROWS;
        object.toWorld[10] = object.scale = 1.0f;
        object.toWorld[3] = -1.0f + 2.0f * static_cast<float>(i % COLUMNS) / COLUMNS;
        object.toWorld[7] = 1.0f - 2.0f * static_cast<float>(i / COLUMNS + 1) / ROWS;
        object.color = tint[0] | tint[1] << 8 | tint[2] << 16 | static_cast<uint32_t>(tint[3]) << 24;
    }

    const uint32_t firstObject = tables.AddObjects(objects);

    for (uint32_t i = 0; i < instances.size(); i++) {
        instances[i] = { firstObject + i, lights[kindOf(i)], materials[kindOf(i)], 0 };
    }

    // It looks for shadows and tests the alpha, and does not blend.
    WorldPipeline pipeline = Building(GxVBF_PNCT, GxBlend_AlphaKey);
    pipeline.shadow = true;
    DrawSquares(test, tables, pipelines, pipeline, instances);
    uint32_t wrong[KINDS] = {};

    for (uint32_t i = 0; i < instances.size(); i++) {
        const Square& square = SQUARES[kindOf(i)];
        const auto channel = [&](uint32_t vertex, uint32_t tint) { return static_cast<float>(vertex * square.tint[tint]) / (255.0f * 255.0f) * 2.0f * square.light; };
        const uint8_t* pixel = test.Pixel(test.color.width * (2 * (i % COLUMNS) + 1) / (2 * COLUMNS), test.color.height * (2 * (i / COLUMNS) + 1) / (2 * ROWS));
        wrong[kindOf(i)] += !(square.drawn ? IsColor(pixel, channel(RED, 0), channel(GREEN, 1), channel(BLUE, 2)) : IsColor(pixel, 0.0f, 0.0f, 1.0f));
    }

    for (uint32_t kind = 0; kind < KINDS; kind++) {
        if (wrong[kind]) {
            printf("  %u squares are wrong of those %s\n", wrong[kind], SQUARES[kind].name);
        }
    }

    Expect(std::count(std::begin(wrong), std::end(wrong), 0u) == KINDS, "in one draw each square has its own shadow, tint and limit");

    for (uint32_t i = 0; i < MAPS; i++) {
        if (slots[i]) {
            test.bindless.RemoveImage(slots[i]);
            test.frames.Retire(images[i]);
        }
    }

    pipelines.Destroy();
    tables.Destroy();
}

/** What the numbers of the files are drawn with. */
static void CheckBuildingNumbers() {
    struct Number {
        uint32_t shader;
        uint32_t textures;
        uint32_t formula;
        uint32_t flags;
        /// The texture of the file that is the first of the record.
        uint32_t first = 0;
    };

    static constexpr uint32_t SOLID = GXVK_MATERIAL_SOLID;
    static constexpr Number NUMBERS[] = {
        { 0, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, 0 },
        { 1, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 2, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 3, 0x3, GXVK_FORMULA_BUILDING_REFLECTION, SOLID },
        { 4, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 5, 0x3, GXVK_FORMULA_BUILDING_REFLECTION, SOLID | GXVK_MATERIAL_METAL },
        { 6, 0x3, GXVK_FORMULA_BUILDING_TWO_LAYERS, 0 },
        { 7, 0x7, GXVK_FORMULA_BUILDING_LAYERS_REFLECTION, 0 },
        { 9, 0x3, GXVK_FORMULA_BUILDING_GLOW, 0 },
        { 11, 0x7, GXVK_FORMULA_BUILDING_LAYERS_SPHERE, 0 },
        { 12, 0x7, GXVK_FORMULA_BUILDING_GLOW_SPHERE, 0 },
        { 15, 0x3, GXVK_FORMULA_BUILDING_LAYERS_GLOW, 0 },
        { 18, 0x7, GXVK_FORMULA_BUILDING_LAYERS_TINTED, 0 },
        { 19, 0x3, GXVK_FORMULA_BUILDING_LAYERS_DOUBLED, 0 },
        { 20, 0x7, GXVK_FORMULA_BUILDING_LAYERS_TINTED, GXVK_MATERIAL_BACK_BY_THIRD },
        { 10, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, 0 },
        { 13, 0x3, GXVK_FORMULA_BUILDING_TWO_LAYERS, SOLID },
        { 16, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, 0 },
        { 21, 0x3, GXVK_FORMULA_BUILDING_BAKED, 0 },
        // More textures than it reads.
        { 13, 0x1FF, GXVK_FORMULA_BUILDING_TWO_LAYERS, SOLID },
        // Without one of those it reads.
        { 3, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 5, 0x2, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 7, 0x3, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 7, 0x5, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 13, 0x0, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        { 18, 0x3, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID },
        // The first of the record is its first layer, never what it reflects, and it needs no other.
        { 23, 0x1FF, GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS, SOLID, 1 },
        { 23, 0x2, GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS, SOLID, 1 },
        { 23, 0x1FD, GXVK_FORMULA_BUILDING_ONE_LAYER, SOLID, 1 },
        // A number no file has.
        { 1000, 0x1, GXVK_FORMULA_BUILDING_ONE_LAYER, 0 },
    };
    bool found = true;

    for (const Number& number : NUMBERS) {
        uint32_t words[9];

        for (uint32_t i = 0; i < std::size(words); i++) {
            words[i] = number.textures & 1u << i ? 100 + i : 0;
        }

        MaterialGpu record = {};
        record.flags = GXVK_MATERIAL_CUTOUT;
        const uint32_t formula = SetBuildingMaterial(record, { number.shader, words });
        found &= formula == number.formula && record.flags == (number.flags | GXVK_MATERIAL_CUTOUT) && (record.textures[0] & GXVK_TEXTURE_NUMBER_MASK) == words[number.first];
    }

    Expect(found, "each number of a building has its formula, and a plain one without its textures");

    bool enough = true;

    for (uint32_t shader = 0; shader < 30; shader++) {
        uint32_t words[9] = { 100, 101, 102, 103, 104, 105, 106, 107, 108 };
        MaterialGpu all = {};
        MaterialGpu counted = {};
        const uint32_t formula = SetBuildingMaterial(all, { shader, words });
        std::fill(std::begin(words) + BuildingTextureCount(shader), std::end(words), 0);
        enough &= SetBuildingMaterial(counted, { shader, words }) == formula && !memcmp(&all, &counted, sizeof(all));
    }

    Expect(enough, "the textures a number is said to need are all it reads");

    // What each number of a file is made of.
    struct Needed {
        uint32_t shader;
        uint32_t textures;
    };

    static constexpr Needed NEEDED[] = { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 2 }, { 4, 1 }, { 5, 2 }, { 6, 2 }, { 7, 3 }, { 9, 2 }, { 10, 1 }, { 11, 3 }, { 12, 3 }, { 13, 2 }, { 15, 2 }, { 16, 1 }, { 18, 3 }, { 19, 2 },
        { 20, 3 }, { 21, 2 }, { 23, 9 } };
    const bool known = std::all_of(std::begin(NEEDED), std::end(NEEDED), [](const Needed& needed) { return BuildingTextureCount(needed.shader) == needed.textures; });

    Expect(known, "a number reads the textures the files say it is made of");

    // The texture repeats in one of the two directions, whatever the material says.
    static constexpr uint32_t U = GXVK_SAMPLER_WRAP_U << GXVK_TEXTURE_SAMPLER_SHIFT;
    static constexpr uint32_t V = GXVK_SAMPLER_WRAP_V << GXVK_TEXTURE_SAMPLER_SHIFT;
    static constexpr uint32_t WORDS[3] = { 100 | U, 101 | V, 102 };
    const auto repeats = [](uint32_t shader, bool wrapU, bool wrapV, uint32_t first, uint32_t second, uint32_t third) {
        MaterialGpu record = {};
        SetBuildingMaterial(record, { shader, WORDS, wrapU, wrapV });
        return record.textures[0] == (100 | first) && record.textures[1] == (101 | second) && record.textures[2] == (third ? 102 | third : 0);
    };
    Expect(repeats(6, false, false, 0, 0, 0) && repeats(13, true, false, U, U, 0) && repeats(21, false, true, V, V, 0), "a material chooses whether all its textures repeat");
    Expect(repeats(3, false, false, 0, U | V, 0) && repeats(5, false, true, V, U | V, 0) && repeats(7, false, false, 0, 0, U | V), "but what is reflected always does");
}

/**
 * The surfaces of the newer buildings, in one draw for each formula: small squares, each with textures, flags and a light its
 * neighbours have not. As in CheckInstances, what is not said to differ among the pixels shows.
 */
static void CheckBuildingSurfaces(Test& test) {
    static constexpr uint32_t COLUMNS = 80;
    static constexpr uint32_t ROWS = 60;
    static constexpr uint32_t TEXTURES = 4;
    /// Red, green, blue, alpha. The last one has no image: it is white.
    static constexpr float COLORS[TEXTURES][4] = { { 0.8f, 0.4f, 0.2f, 0.8f }, { 0.2f, 0.8f, 0.4f, 0.6f }, { 0.4f, 0.2f, 0.8f, 0.2f }, { 1.0f, 1.0f, 1.0f, 1.0f } };
    static constexpr float LIMIT = 0.5f;
    static constexpr float OUTSIDE = 0.6f;
    static constexpr float INSIDE = 0.1f;
    static constexpr uint32_t FLAGS = 4;
    static constexpr uint32_t LIGHTS = 2;
    static constexpr uint32_t KINDS = TEXTURES * FLAGS * LIGHTS;

    test.MakeTargets(480, 360);
    WorldTables tables;
    WorldPipelines pipelines;
    tables.Create(test.context, test.frames);
    pipelines.Create(test.pipelines, test.makers);
    SetSamplers(test, tables);

    Image images[TEXTURES];
    uint32_t slots[TEXTURES] = {};
    uint32_t words[TEXTURES] = {};
    const VkCommandBuffer commands = test.frames.Commands();

    for (uint32_t i = 0; i < TEXTURES; i++) {
        words[i] = tables.CreateTexture();

        if (i == TEXTURES - 1) {
            continue;
        }

        ImageDesc desc;
        desc.width = desc.height = 4;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = "Texture of a building";
        Image& image = images[i];
        image = test.context.CreateImage(desc);
        const VkImageSubresourceRange range = { image.aspect, 0, 1, 0, 1 };
        Transition(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        const VkClearColorValue value = { { COLORS[i][0], COLORS[i][1], COLORS[i][2], COLORS[i][3] } };
        vkCmdClearColorImage(commands, image.handle, image.layout, &value, 1, &range);
        Transition(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        slots[i] = test.bindless.AddImage(image.view);
        tables.SetTexture(words[i], slots[i]);
    }

    LightGpu none = {};
    none.rule = GXVK_LIGHT_NONE;
    none.fogOffset = 1.0f;
    none.fogDensity = 1.0f;
    LightGpu inside = none;
    SetColor(inside.ambient, INSIDE, INSIDE, INSIDE);
    LightGpu between = none;
    between.rule = GXVK_LIGHT_BETWEEN;
    SetColor(between.ambient, OUTSIDE, OUTSIDE, OUTSIDE);
    between.inside = tables.AddLight(inside, {});
    const uint32_t lights[LIGHTS] = { tables.AddLight(none, {}), tables.AddLight(between, {}) };
    uint32_t materials[KINDS];

    for (uint32_t kind = 0; kind < KINDS; kind++) {
        MaterialGpu material = {};
        material.alphaTest = LIMIT;
        material.flags = (kind / TEXTURES % FLAGS) & 1 ? GXVK_MATERIAL_SOLID : 0;
        material.flags |= (kind / TEXTURES % FLAGS) & 2 ? GXVK_MATERIAL_METAL | GXVK_MATERIAL_BACK_BY_THIRD : 0;

        for (uint32_t i = 0; i < 3; i++) {
            material.textures[i] = words[(kind + i) % TEXTURES];
        }

        material.textures[GXVK_BUILDING_REFLECTED] = words[(kind + 3) % TEXTURES];

        materials[kind] = tables.CreateMaterial(material);
    }

    std::vector<ObjectGpu> objects(COLUMNS * ROWS);
    std::vector<InstanceGpu> instances(COLUMNS * ROWS);
    const auto kindOf = [](uint32_t number) { return (number + number / COLUMNS * 5) % KINDS; };

    for (uint32_t i = 0; i < objects.size(); i++) {
        ObjectGpu& object = objects[i];
        object.toWorld[0] = 4.0f / COLUMNS;
        object.toWorld[5] = 2.0f / ROWS;
        object.toWorld[10] = object.scale = 1.0f;
        object.toWorld[3] = -1.0f + 2.0f * static_cast<float>(i % COLUMNS) / COLUMNS;
        object.toWorld[7] = 1.0f - 2.0f * static_cast<float>(i / COLUMNS + 1) / ROWS;
        object.color = UINT32_MAX;
    }

    const uint32_t firstObject = tables.AddObjects(objects);

    for (uint32_t i = 0; i < instances.size(); i++) {
        instances[i] = { firstObject + i, lights[kindOf(i) / (TEXTURES * FLAGS)], materials[kindOf(i)], 0 };
    }

    // The squares have no second color: of two layers, only the first shows.
    static constexpr uint32_t FORMULAS[] = { GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_FORMULA_BUILDING_TWO_LAYERS, GXVK_FORMULA_BUILDING_REFLECTION, GXVK_FORMULA_BUILDING_LAYERS_REFLECTION, GXVK_FORMULA_BUILDING_BAKED,
        GXVK_FORMULA_BUILDING_GLOW, GXVK_FORMULA_BUILDING_GLOW_SPHERE, GXVK_FORMULA_BUILDING_LAYERS_GLOW, GXVK_FORMULA_BUILDING_LAYERS_DOUBLED, GXVK_FORMULA_BUILDING_LAYERS_SPHERE, GXVK_FORMULA_BUILDING_LAYERS_TINTED,
        GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS };
    static constexpr float HALF = 127.0f / 255.0f;
    static constexpr float WEIGHT = ALPHA / 255.0f;
    bool right = true;

    for (const uint32_t formula : FORMULAS) {
        WorldPipeline pipeline = Building(GxVBF_PNCT, GxBlend_AlphaKey);
        pipeline.formula = formula;
        DrawSquares(test, tables, pipelines, pipeline, instances);
        uint32_t wrong = 0;

        for (uint32_t i = 0; i < instances.size(); i++) {
            const uint32_t kind = kindOf(i);
            const float (&first)[4] = COLORS[kind % TEXTURES];
            const float (&second)[4] = COLORS[(kind + 1) % TEXTURES];
            const float (&third)[4] = COLORS[(kind + 2) % TEXTURES];
            const float (&fourth)[4] = COLORS[(kind + 3) % TEXTURES];
            const bool solid = (kind / TEXTURES % FLAGS) & 1 || formula == GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS;
            const bool metal = (kind / TEXTURES % FLAGS) & 2;
            const float received = kind / (TEXTURES * FLAGS) ? HALF * (INSIDE + (OUTSIDE - INSIDE) * WEIGHT) : 0.0f;
            const auto channel = [&](uint32_t vertex, uint32_t c) {
                const float light = static_cast<float>(vertex) / 255.0f + received;
                const auto mix = [](float from, float to, float share) { return from + (to - from) * share; };
                // Of the first two layers alone: the third has no weight, and the fourth is missing.
                const auto layers = [&](uint32_t i) { return mix(first[i], second[i], static_cast<float>(LAYER_WEIGHTS[1]) / static_cast<float>(LAYER_WEIGHTS[0] + LAYER_WEIGHTS[1])); };

                switch (formula) {
                    case GXVK_FORMULA_BUILDING_REFLECTION: return first[c] * light * 2.0f + second[c] * first[3] * (metal ? first[c] : 1.0f);
                    case GXVK_FORMULA_BUILDING_LAYERS_REFLECTION: return first[c] * light * 2.0f + first[c] * first[3] * third[c];
                    case GXVK_FORMULA_BUILDING_BAKED: return first[c] * 0.875f * (light + second[c] * 1.38f) * 2.0f;
                    case GXVK_FORMULA_BUILDING_GLOW: return first[c] * light * 2.0f + second[c] * second[3];
                    case GXVK_FORMULA_BUILDING_GLOW_SPHERE: return first[c] * light * 2.0f + first[c] * first[3] * second[c] + third[c] * third[3];
                    case GXVK_FORMULA_BUILDING_LAYERS_DOUBLED: return first[c] * second[c] * 2.0f * light * 2.0f;
                    case GXVK_FORMULA_BUILDING_LAYERS_SPHERE: return mix(mix(first[c] * second[c] * 2.0f, third[c], third[3]), first[c], first[3]) * light * 2.0f;
                    case GXVK_FORMULA_BUILDING_LAYERS_TINTED: return mix(mix(first[c], second[c], second[3]), first[c], metal ? third[3] : 1.0f) * third[c] * 2.0f * light * 2.0f;
                    case GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS: return layers(c) * light * 2.0f + layers(c) * layers(3) * fourth[c];
                    default: return first[c] * light * 2.0f;
                }
            };
            const uint8_t* pixel = test.Pixel(test.color.width * (2 * (i % COLUMNS) + 1) / (2 * COLUMNS), test.color.height * (2 * (i / COLUMNS) + 1) / (2 * ROWS));
            const bool drawn = solid || first[3] > LIMIT;
            wrong += !(drawn ? IsColor(pixel, channel(RED, 0), channel(GREEN, 1), channel(BLUE, 2)) : IsColor(pixel, 0.0f, 0.0f, 1.0f));
        }

        if (wrong) {
            printf("  %u squares are wrong with formula %u\n", wrong, formula);
        }

        right &= wrong == 0;
    }

    Expect(right, "in one draw each surface of a building has its own textures, flags and light");

    for (uint32_t i = 0; i < TEXTURES; i++) {
        if (slots[i]) {
            test.bindless.RemoveImage(slots[i]);
            test.frames.Retire(images[i]);
        }
    }

    pipelines.Destroy();
    tables.Destroy();
}

static void CheckModelSurfaces() {
    struct Combiner {
        uint16_t shader;
        uint32_t textures;
        std::optional<uint32_t> formula;
    };

    static constexpr Combiner COMBINERS[] = {
        { 0x00, 1, GXVK_FORMULA_MODEL_OPAQUE },
        { 0x10, 1, GXVK_FORMULA_MODEL_MOD },
        { 0x40, 1, GXVK_FORMULA_MODEL_MOD2X },
        // As CM2Shared::GetEffect: a number no file has is Mod.
        { 0x60, 1, GXVK_FORMULA_MODEL_MOD },
        { 0x01, 2, GXVK_FORMULA_MODEL_OPAQUE_MOD },
        { 0x05, 2, GXVK_FORMULA_MODEL_OPAQUE_MOD },
        { 0x14, 2, GXVK_FORMULA_MODEL_MOD_MOD2X },
        { 0x41, 2, GXVK_FORMULA_MODEL_MOD_MOD2X },
        { 0x44, 2, GXVK_FORMULA_MODEL_MOD2X_MOD2X },
        { 0x31, 2, GXVK_FORMULA_MODEL_ADD_MOD },
        // None at all are two that are missing.
        { 0x00, 0, GXVK_FORMULA_MODEL_OPAQUE_OPAQUE },
        { 0x10, 0, GXVK_FORMULA_MODEL_MOD_OPAQUE },
        { 0x8001, 2, GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA },
        { 0x8002, 2, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA },
        { 0x8003, 2, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA },
        // For the programs of the game: no file of its own asks for them.
        { 0x20, 1, std::nullopt },
        { 0x30, 1, std::nullopt },
        { 0x50, 1, std::nullopt },
        { 0x20, 2, std::nullopt },
        { 0x21, 2, std::nullopt },
        { 0x30, 2, std::nullopt },
        { 0x33, 2, std::nullopt },
        { 0x34, 2, std::nullopt },
        { 0x40, 2, std::nullopt },
        { 0x43, 2, std::nullopt },
        { 0x46, 2, std::nullopt },
        { 0x51, 2, std::nullopt },
        { 0x61, 2, std::nullopt },
        { 0x71, 2, std::nullopt },
        { 0x8000, 2, std::nullopt },
        { 0x8004, 2, std::nullopt },
    };
    const bool found = std::ranges::all_of(COMBINERS, [](const Combiner& combiner) {
        MaterialGpu record = {};
        const std::optional<ModelProgram> program = SetModelMaterial(record, { .shader = combiner.shader, .textureCount = combiner.textures, .textures = { 100, 101 } });
        return program.has_value() == combiner.formula.has_value() && (!program || program->formula == *combiner.formula)
            && (!combiner.formula || (record.textures[0] == 100 && record.textures[1] == (combiner.textures != 1 ? 101 : 0)));
    });
    Expect(found, "each combiner of a model has its formula, and those no file asks for have none");

    constexpr uint32_t WEIGHTS = 1u << GXVK_INPUT_BLENDWEIGHT;
    constexpr uint32_t BONES = 1u << GXVK_INPUT_BLENDINDICES;
    constexpr uint32_t SECOND = 1u << (GXVK_INPUT_TEXCOORD0 + 1);
    const auto leavesOut = [](const ModelSurface& surface, uint32_t unread) {
        MaterialGpu record = {};
        return SetModelMaterial(record, surface).value_or(ModelProgram()).unread == unread;
    };
    Expect(leavesOut({ .shader = 0x10, .boneInfluences = 0 }, WEIGHTS | BONES | SECOND) && leavesOut({ .shader = 0x10, .boneInfluences = 1 }, WEIGHTS | SECOND) && leavesOut({ .shader = 0x10, .boneInfluences = 2 }, SECOND)
            && leavesOut({ .shader = 0x10, .secondCoordinates = true }, 0) && leavesOut({ .shader = 0x11, .textureCount = 2 }, 0) && leavesOut({ .shader = 0x18, .textureCount = 2 }, SECOND)
            && leavesOut({ .shader = 0x91, .textureCount = 2 }, SECOND) && leavesOut({ .shader = 0x8001, .textureCount = 2 }, SECOND)
            // A sphere map of its own, then that of a second texture there is not.
            && leavesOut({ .shader = 0x90, .secondCoordinates = true }, SECOND) && leavesOut({ .shader = 0x18, .secondCoordinates = true }, 0),
        "a model reads of its vertices only what its bones and textures need");

    struct Newer {
        ModelSurface surface;
        /// Nothing for one no formula draws.
        std::optional<uint32_t> formula;
        /// GXVK_MODEL_COORDINATES_* of the first texture, then of the second.
        uint32_t first = 0;
        uint32_t second = 0;
        bool readsSecondSet = false;
    };
    constexpr uint32_t SPHERE = GXVK_MODEL_COORDINATES_SPHERE;
    constexpr uint32_t MOVED = GXVK_MODEL_COORDINATES_MOVED;
    const Newer newer[] = {
        // The numbers of the stock client are other effects here.
        { { .shader = 0x8000, .textureCount = 2 }, GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA, 0, SPHERE },
        { { .shader = 0x8001, .textureCount = 2, .moves = { true, true } }, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA, MOVED, SPHERE },
        { { .shader = 0x8002, .textureCount = 2 }, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA, 0, SPHERE },
        { { .shader = 0x8003, .textureCount = 3 }, std::nullopt },
        { { .shader = 0x8004, .textureCount = 2 }, std::nullopt },
        { { .shader = 0x8005, .textureCount = 2 }, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA },
        { { .shader = 0x8015, .textureCount = 2 }, std::nullopt },
        { { .shader = 0x8020 }, GXVK_FORMULA_MODEL_OPAQUE },
        { { .shader = 0x8021, .textureCount = 2 }, std::nullopt },
        { { .shader = 0x8022 }, std::nullopt },
        // One texture.
        { { .shader = 0x0010, .moves = { true } }, GXVK_FORMULA_MODEL_MOD, MOVED },
        { { .shader = 0x4010, .moves = { true } }, GXVK_FORMULA_MODEL_MOD, MOVED, 0, true },
        { { .shader = 0x4090 }, GXVK_FORMULA_MODEL_MOD, SPHERE },
        // Two: the second set only where the number says it, and what an opaque surface adds has an alpha.
        { { .shader = 0x4011, .textureCount = 2, .moves = { true, true } }, GXVK_FORMULA_MODEL_MOD_MOD, MOVED, MOVED, true },
        { { .shader = 0x0011, .textureCount = 2 }, GXVK_FORMULA_MODEL_MOD_MOD },
        { { .shader = 0x0003, .textureCount = 2 }, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA },
        { { .shader = 0x4007, .textureCount = 2 }, GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA, 0, 0, true },
        { { .shader = 0x401E, .textureCount = 2, .moves = { true, true } }, GXVK_FORMULA_MODEL_MOD_MOD2X_NA, MOVED, SPHERE },
        { { .shader = 0x4091, .textureCount = 2 }, GXVK_FORMULA_MODEL_MOD_MOD, SPHERE, 0 },
        { { .shader = 0x4014, .textureCount = 3 }, GXVK_FORMULA_MODEL_MOD_MOD2X, 0, 0, true },
        // Two textures on the first set: when one of them moves, nothing tells what the other does.
        { { .shader = 0x0014, .textureCount = 2 }, GXVK_FORMULA_MODEL_MOD_MOD2X },
        { { .shader = 0x0014, .textureCount = 2, .moves = { false, true } }, std::nullopt },
        { { .shader = 0x0014, .textureCount = 2, .moves = { true, false } }, std::nullopt },
        { { .shader = 0x0091, .textureCount = 2, .moves = { false, true } }, std::nullopt },
        { { .shader = 0x8005, .textureCount = 2, .moves = { false, true } }, std::nullopt },
        // A blend the game has not.
        { { .shader = 0x0010, .blend = M2BLEND_COUNT }, std::nullopt },
    };
    const bool read = std::ranges::all_of(newer, [](const Newer& wanted) {
        MaterialGpu record = {};
        ModelSurface surface = wanted.surface;
        surface.newer = true;
        surface.textures[0] = 100;
        surface.textures[1] = 101;
        const std::optional<ModelProgram> program = SetModelMaterial(record, surface);

        if (!program || !wanted.formula) {
            return program.has_value() == wanted.formula.has_value();
        }

        return program->formula == *wanted.formula && program->unread == (wanted.readsSecondSet ? 0 : SECOND) && record.flags >> GXVK_MODEL_COORDINATES_SHIFT == (wanted.first | wanted.second << GXVK_MODEL_COORDINATES_BITS)
            && record.textures[0] == 100 && record.textures[1] == (*wanted.formula >= GXVK_FORMULA_MODELS_TWO_TEXTURES ? 101 : 0);
    });
    Expect(read, "the numbers of a newer model ask for the same formulas where one of them does what they say, and for none elsewhere");
}

static void CheckModelPipelines(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    WorldPipelines pipelines;
    pipelines.Create(test.pipelines, test.makers);
    pipelines.Update(targets);
    bool made = true;
    bool refused = true;

    for (uint32_t formula = GXVK_FORMULA_MODELS_FIRST; formula <= GXVK_FORMULA_MODELS_LAST; formula++) {
        for (uint32_t number = 0; number < 4; number++) {
            WorldPipeline pipeline = Building(GxVBF_PBNT2, number & 1 ? GxBlend_AlphaKey : GxBlend_Opaque);
            pipeline.formula = formula;
            pipeline.shadow = number & 2;
            made &= pipelines.Get(pipeline, targets) != VK_NULL_HANDLE;
            pipeline.vertices = GxVBF_PNT2;
            refused &= pipelines.Get(pipeline, targets) == VK_NULL_HANDLE;
        }
    }

    Expect(made, "each formula of a model has its pipelines");
    Expect(refused, "and none for vertices without bones");
    pipelines.Destroy();
}

/// What a vertex leaves out is part of what names a pipeline, up to the targets that come later.
static void CheckUnreadInputs(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    const TargetFormats smooth = { test.desc.colorFormat, test.desc.depthFormat, test.context.Samples(4) };
    static constexpr uint32_t UNREAD[] = { 1u << GXVK_INPUT_BLENDWEIGHT, 1u << GXVK_INPUT_BLENDWEIGHT | 1u << GXVK_INPUT_BLENDINDICES, 1u << (GXVK_INPUT_TEXCOORD0 + 1),
        1u << GXVK_INPUT_BLENDWEIGHT | 1u << GXVK_INPUT_BLENDINDICES | 1u << (GXVK_INPUT_TEXCOORD0 + 1) };
    constexpr uint32_t COUNT = static_cast<uint32_t>(std::size(UNREAD));
    WorldPipelines pipelines;
    pipelines.Create(test.pipelines, test.makers);
    pipelines.Update(targets);
    std::array<WorldPipeline, COUNT> leaving;

    for (uint32_t i = 0; i < COUNT; i++) {
        leaving[i] = Building(GxVBF_PBNT2, GxBlend_Alpha);
        leaving[i].formula = GXVK_FORMULA_MODEL_MOD;
        leaving[i].unread = UNREAD[i];
        pipelines.Prepare(leaving[i]);
    }

    // How many different ones there are, 0 when one is not ready.
    const auto different = [&](const TargetFormats& backBuffer) {
        std::vector<VkPipeline> found;

        for (const WorldPipeline& pipeline : leaving) {
            if (!Wait(pipelines, pipeline, backBuffer)) {
                return size_t(0);
            }

            const std::optional<VkPipeline> ready = pipelines.TryGet(pipeline, backBuffer);

            if (ready && *ready && std::ranges::find(found, *ready) == found.end()) {
                found.push_back(*ready);
            }
        }

        return found.size();
    };
    uint32_t created = test.pipelines.m_created;
    pipelines.Update(targets);
    Expect(different(targets) == COUNT && test.pipelines.m_created - created == COUNT, "each set of numbers a vertex leaves out has a pipeline, made once");
    created = test.pipelines.m_created;
    pipelines.Update(smooth);
    pipelines.FinishStandIns();
    Expect(different(smooth) == COUNT && test.pipelines.m_created - created == COUNT, "and another for the next targets, and no other than those");
    pipelines.Destroy();
}

void CheckWorldPipelines(Test& test) {
    CheckBuildingNumbers();
    CheckModelSurfaces();
    CheckModelPipelines(test);
    CheckUnreadInputs(test);
    CheckPreparation(test);
    CheckNoWait(test);
    CheckBackBuffers(test);
    CheckPicture(test);
    CheckInstances(test);
    CheckBuildingSurfaces(test);
}
