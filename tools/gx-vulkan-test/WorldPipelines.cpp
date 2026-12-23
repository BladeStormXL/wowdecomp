// The pipelines of our world programs, asked for ahead or by a draw, and a picture the programs draw from the tables.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "engine/graphics/device/world-programs/Formulas.h"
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
    pipelines.Create(test.pipelines);
    pipelines.Update(targets);
    Expect(!early && Wait(pipelines, opaque, targets), "a pipeline that was asked for before there is a device is made with it");
    const uint32_t created = test.pipelines.m_created;
    const VkPipeline made = pipelines.Get(opaque, targets);
    Expect(made && test.pipelines.m_created == created, "a draw takes it");
    WorldPipeline other = opaque;
    other.culling = 0;
    other.depthWrite = false;
    other.depthFunc = GxCmp_Equal;
    Expect(pipelines.Get(other, targets) == made && pipelines.Get(Building(GxVBF_PNCT, GxBlend_AlphaKey), targets) == made && test.pipelines.m_created == created,
        "what is dynamic, or draws alike, is the same one");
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

static void SetColor(float3& color, float red, float green, float blue) {
    color[0] = red;
    color[1] = green;
    color[2] = blue;
}

static bool Shows(const Test& test, uint32_t column, float red, float green, float blue) {
    const uint8_t* pixel = test.Pixel(test.color.width * (2 * column + 1) / 8, test.color.height / 4);
    const float colors[3] = { blue, green, red };
    bool shows = true;

    for (uint32_t i = 0; i < 3; i++) {
        shows &= abs(static_cast<int32_t>(pixel[i]) - static_cast<int32_t>(std::min(colors[i], 1.0f) * 255.0f + 0.5f)) <= 1;
    }

    if (!shows) {
        printf("  column %u (B, G, R) %u %u %u, not %.0f %.0f %.0f\n", column, pixel[0], pixel[1], pixel[2], blue * 255.0f, green * 255.0f, red * 255.0f);
    }

    return shows;
}

/**
 * Four squares side by side in the upper half: one draw of four instances, each with a light setting or a material of its own.
 */
static void CheckPicture(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    WorldTables tables;
    WorldPipelines pipelines;
    tables.Create(test.context, test.frames);
    pipelines.Create(test.pipelines);

    for (uint32_t kind = 0; kind < GXVK_SAMPLER_KINDS; kind++) {
        SamplerDesc sampler;
        sampler.compare = kind & GXVK_SAMPLER_COMPARE;
        tables.SetSampler(kind, test.bindless.Sampler(sampler));
    }

    ViewGpu view = {};
    view.viewProjection[0] = view.viewProjection[5] = view.viewProjection[10] = view.viewProjection[15] = 1.0f;
    view.toView[0] = view.toView[5] = view.toView[10] = 1.0f;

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
    sun.ambient[0][0] = sun.ambient[0][1] = sun.ambient[0][2] = 0.25f;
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

    const uint32_t firstInstance = tables.AddInstances(instances);

    // The colour is (0.4, 0.2, 0.1), with an alpha of 0.8; in memory blue comes first.
    const Vertex square[4] = {
        { { 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { 26, 51, 102, 204 }, { 0.0f, 0.0f } },
        { { 0.5f, 0.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { 26, 51, 102, 204 }, { 1.0f, 0.0f } },
        { { 0.0f, 1.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { 26, 51, 102, 204 }, { 0.0f, 1.0f } },
        { { 0.5f, 1.0f, 0.5f }, { 0.0f, 0.0f, -3.0f }, { 26, 51, 102, 204 }, { 1.0f, 1.0f } },
    };
    const uint16_t order[6] = { 0, 1, 2, 2, 1, 3 };
    const Slice vertices = test.frames.Upload(sizeof(square), sizeof(Vertex));
    const Slice indices = test.frames.Upload(sizeof(order), sizeof(uint16_t));
    memcpy(vertices.data, square, sizeof(square));
    memcpy(indices.data, order, sizeof(order));

    WorldPush push = {};
    push.view = tables.Resolve(tables.AddView(view));
    push.tables.address = tables.Root();
    const VkPipeline pipeline = pipelines.Get(Building(GxVBF_PNCT, GxBlend_Opaque), targets);
    const VkCommandBuffer commands = test.BeginPass();
    const VkDeviceSize stride = sizeof(Vertex);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindVertexBuffers2(commands, 0, 1, &vertices.buffer, &vertices.offset, nullptr, &stride);
    vkCmdBindIndexBuffer(commands, indices.buffer, indices.offset, VK_INDEX_TYPE_UINT16);
    vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, offsetof(WorldPush, spare), &push);
    vkCmdDrawIndexed(commands, 6, 4, 0, 0, tables.Resolve(firstInstance));
    vkCmdEndRendering(commands);
    test.ReadBack();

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

void CheckWorldPipelines(Test& test) {
    CheckPreparation(test);
    CheckPicture(test);
}
