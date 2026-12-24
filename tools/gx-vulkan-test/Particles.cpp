// The particles of the tables: their styles, their room in a frame, and quads that a program makes of them.
#include <algorithm>
#include <memory>
#include <vector>
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "tools/gx-vulkan-test/Reading.h"

/// A reading of a style, recorded now.
static std::unique_ptr<Reading> ReadStyle(Test& test, WorldTables& tables, uint32_t style) {
    ReadPush push;
    push.emitter = AddEmitter(tables, style);
    return std::make_unique<Reading>(test, tables, push);
}

static bool Shows(const std::unique_ptr<Reading>& reading, uint32_t seed) {
    return Same(reading->Results().style, Filled<ParticleStyleGpu>(seed));
}

static void CheckStyles(Test& test) {
    WorldTables tables;
    tables.Create(test.context, test.frames);
    Expect(!tables.CreateParticleStyle(std::vector<ParticleRowGpu>(GXVK_STYLE_ROWS - 1)), "a style that is not whole has no number");

    const uint32_t first = tables.CreateParticleStyle(FilledStyle(1));
    const uint32_t second = tables.CreateParticleStyle(FilledStyle(2));
    Expect(first && second && first != second && tables.CreateParticleStyle(FilledStyle(1)) == first, "styles that are alike have one number, others have their own");
    const auto readFirst = ReadStyle(test, tables, first);
    const auto readSecond = ReadStyle(test, tables, second);

    // One of its two users lets it go, then the other, while the draws above are not even submitted.
    tables.DestroyParticleStyle(first);
    tables.EndFrame();
    Expect(tables.CreateParticleStyle(FilledStyle(1)) == first, "a style lives as long as one of its users");
    tables.DestroyParticleStyle(first);
    tables.DestroyParticleStyle(first);
    const uint32_t meanwhile = tables.CreateParticleStyle(FilledStyle(3));
    const auto readMeanwhile = ReadStyle(test, tables, meanwhile);
    tables.EndFrame();
    test.frames.Finish();
    Expect(Shows(readFirst, 1) && Shows(readSecond, 2) && Shows(readMeanwhile, 3) && meanwhile != first, "a program reads every member of a style, even one that has been let go since");
    tables.EndFrame();
    Expect(tables.CreateParticleStyle(FilledStyle(4)) == first, "its rows are given again once the GPU is done");

    // More than the table starts with, of two sizes, then every second one goes and larger ones come.
    std::vector<uint32_t> styles;

    for (uint32_t i = 0; i < 4000; i++) {
        styles.push_back(tables.CreateParticleStyle(FilledStyle(100 + i)));
    }

    const auto grown = ReadStyle(test, tables, styles.back());
    const auto kept = ReadStyle(test, tables, second);
    test.frames.Finish();
    Expect(Shows(grown, 4099) && Shows(kept, 2), "the table of the styles grows, and keeps those it had");

    for (uint32_t i = 0; i < styles.size(); i++) {
        if (i % 4 < 2) {
            tables.DestroyParticleStyle(styles[i]);
        }
    }

    tables.EndFrame();
    tables.EndFrame();
    const uint32_t end = styles.back();
    bool inHoles = true;
    std::vector<uint32_t> larger;

    for (uint32_t i = 0; i < 1000; i++) {
        // Twice the rows of the others: it takes the place of two neighbours.
        std::vector<ParticleRowGpu> rows = FilledStyle(5000 + i);
        rows.resize(2 * (GXVK_STYLE_ROWS + 1));
        larger.push_back(tables.CreateParticleStyle(rows));
        inHoles &= larger.back() && larger.back() < end;
    }

    bool right = true;
    std::vector<std::unique_ptr<Reading>> readings;

    for (uint32_t i = 0; i < 1000; i += 37) {
        readings.push_back(ReadStyle(test, tables, larger[i]));
        readings.push_back(ReadStyle(test, tables, styles[i * 4 + 2]));
    }

    test.frames.Finish();

    for (uint32_t i = 0; i < readings.size(); i += 2) {
        const uint32_t number = i / 2 * 37;
        right &= Shows(readings[i], 5000 + number) && Shows(readings[i + 1], 100 + number * 4 + 2);
    }

    Expect(inHoles && right, "neighbours that left make room for a larger one, and those between them stay as they are");
    tables.Destroy();
}

static void CheckRoom(Test& test) {
    WorldTables tables;
    tables.Create(test.context, test.frames);
    ParticleRoom room;
    Expect(!tables.AddParticles(room, 0, 1) && tables.AddParticles(room, 3, 2) && room.particles.size() == 3 && room.emitters.size() == 2 && room.commands.size() == 2,
        "a pass has room for its particles, its emitters and their commands");
    room.particles[2] = Filled<ParticleGpu>(1);
    // The second pass has the tables grow, before the first one is written.
    ParticleRoom large;
    Expect(tables.AddParticles(large, 100000, 5000) && large.firstParticle == room.firstParticle + 3 && large.firstEmitter == room.firstEmitter + 2 && large.firstCommand == room.firstCommand + 2,
        "another one goes on after it in larger tables");
    ParticleEmitterGpu emitter = Filled<ParticleEmitterGpu>(2);
    emitter.style = 0;
    room.emitters[1] = emitter;
    large.particles[99999] = Filled<ParticleGpu>(3);
    large.emitters[4999] = emitter;
    ReadPush push;
    push.particle = room.firstParticle + 2;
    push.emitter = room.firstEmitter + 1;
    const Reading first(test, tables, push);
    push.particle = large.firstParticle + 99999;
    push.emitter = large.firstEmitter + 4999;
    const Reading last(test, tables, push);
    test.frames.Finish();
    Expect(Same(first.Results().particle, Filled<ParticleGpu>(1)) && Same(first.Results().emitter, emitter), "what is written after the tables grew is read as what was there before");
    Expect(Same(last.Results().particle, Filled<ParticleGpu>(3)) && Same(last.Results().emitter, emitter), "so is the last of the larger tables");

    const VkDeviceSize limit = test.context.m_maxBufferBytes;
    test.context.m_maxBufferBytes = 1024 * 1024;
    Expect(!tables.AddParticles(room, 400000, 1), "a pass there is no memory for has no room");
    test.context.m_maxBufferBytes = limit;
    // The other tables may have grown, and the copy of what they held is not submitted yet.
    test.frames.Finish();
    tables.Destroy();
}

/// The colour of the middle of a column, of four side by side, in the upper half of the picture.
static bool IsColor(const Test& test, uint32_t column, uint8_t red, uint8_t green, uint8_t blue) {
    const uint8_t* pixel = test.Pixel(test.color.width * (2 * column + 1) / 8, test.color.height / 4);
    const uint8_t expected[3] = { blue, green, red };
    const bool same = std::equal(expected, expected + 3, pixel, [](uint8_t a, uint8_t b) { return abs(a - b) <= 1; });

    if (!same) {
        printf("  column %u (B, G, R) %u %u %u, not %u %u %u\n", column, pixel[0], pixel[1], pixel[2], blue, green, red);
    }

    return same;
}

/**
 * Three emitters of one indirect draw. The first has two particles, the others one: one column each.
 */
static void CheckPicture(Test& test) {
    const TargetFormats targets = { test.desc.colorFormat, test.desc.depthFormat, VK_SAMPLE_COUNT_1_BIT };
    WorldTables tables;
    WorldPipelines pipelines;
    tables.Create(test.context, test.frames);
    pipelines.Create(test.pipelines, test.makers);

    for (uint32_t kind = 0; kind < GXVK_SAMPLER_KINDS; kind++) {
        SamplerDesc sampler;
        sampler.compare = kind & GXVK_SAMPLER_COMPARE;
        tables.SetSampler(kind, test.bindless.Sampler(sampler));
    }

    ViewGpu view = {};
    view.viewProjection[0] = view.viewProjection[5] = view.viewProjection[10] = view.viewProjection[15] = 1.0f;
    view.toView[0] = view.toView[5] = view.toView[10] = 1.0f;

    // From (200, 100, 0) at birth to (0, 100, 200) at death.
    ParticleStyleGpu style = {};
    style.flags = GXVK_STYLE_HEAD | GXVK_STYLE_SHORT_CURVES;
    style.columns = style.cells = 1;
    style.cellSize[0] = style.cellSize[1] = 1.0f;
    style.twinkleOn = style.twinkleBase = 1.0f;
    style.colorKeys = GXVK_STYLE_ROWS | 2 << 16;
    const auto head = std::bit_cast<std::array<ParticleRowGpu, GXVK_STYLE_ROWS>>(style);
    std::vector<ParticleRowGpu> rows(head.begin(), head.end());
    rows.resize(GXVK_STYLE_ROWS + 2 * GXVK_SHORT_KEY_ROWS);
    const auto row = [](float x, float y, float z, float w) { return std::bit_cast<ParticleRowGpu>(std::array { x, y, z, w }); };
    rows[GXVK_STYLE_ROWS + GXVK_SHORT_KEY_ROWS] = row(200.0f, 100.0f, 0.0f, 255.0f);
    rows[GXVK_STYLE_ROWS + GXVK_SHORT_KEY_ROWS + 1] = row(-200.0f, 0.0f, 200.0f, 0.0f);
    rows[GXVK_STYLE_ROWS + GXVK_SHORT_KEY_ROWS + 2] = row(0.2f, 0.0f, 0.0f, 0.0f);

    // A fog that leaves half of the colour, and light from above that lets three quarters of the red through.
    LightGpu light = {};
    light.ambient[0] = 0.75f;
    light.ambient[1] = 1.0f;
    light.fogOffset = 0.5f;
    light.fogDensity = 1.0f;
    light.fogColor[1] = 1.0f;

    ParticleRoom room;
    tables.AddParticles(room, 10, 7);
    const uint32_t lightNumber = tables.Resolve(tables.AddLight(light, {}));
    const uint32_t styleNumber = tables.CreateParticleStyle(rows);

    for (uint32_t i = 0; i < 4; i++) {
        ParticleGpu particle = {};
        particle.age = i == 1 ? 5.0f : 0.0f;
        particle.position[0] = -0.75f + 0.5f * static_cast<float>(i);
        particle.position[1] = 0.5f;
        particle.position[2] = 0.5f;
        room.particles[i] = particle;
    }

    for (uint32_t i = 0; i < 3; i++) {
        ParticleEmitterGpu emitter = {};
        emitter.toView[0] = emitter.toView[5] = emitter.toView[10] = 1.0f;
        emitter.firstParticle = room.firstParticle + (i ? i + 1 : 0);
        emitter.style = styleNumber;
        emitter.light = lightNumber;
        emitter.flags = i == 1 ? GXVK_PARTICLES_FOG_LIGHT << GXVK_PARTICLES_FOG_SHIFT : i == 2 ? GXVK_PARTICLES_LIT : 0;
        emitter.life = 10.0f;
        emitter.alphaScale = emitter.sizeScale = 1.0f;
        room.emitters[i] = emitter;
        ParticleCommand command;
        command.indexCount = i ? 6 : 12;
        command.firstInstance = room.firstEmitter + i;
        room.commands[i + 2] = command;
    }

    // One without a style, over the first column.
    ParticleEmitterGpu unstyled = {};
    unstyled.toView[0] = unstyled.toView[5] = unstyled.toView[10] = 1.0f;
    unstyled.firstParticle = room.firstParticle;
    unstyled.life = 10.0f;
    unstyled.alphaScale = unstyled.sizeScale = 1.0f;
    room.emitters[3] = unstyled;
    ParticleCommand none;
    none.indexCount = 12;
    none.firstInstance = room.firstEmitter + 3;
    room.commands[5] = none;
    // The commands above are in a table that another pass has grow.
    const VkBuffer before = tables.ParticleCommands();
    ParticleRoom large;
    Expect(tables.AddParticles(large, 1, 5000) && tables.ParticleCommands() != before, "the table of the commands grows after some are written");

    const uint16_t order[12] = { 0, 1, 2, 3, 2, 1, 4, 5, 6, 7, 6, 5 };
    const Slice indices = test.frames.Upload(sizeof(order), sizeof(uint16_t));
    memcpy(indices.data, order, sizeof(order));
    WorldPush push = {};
    push.view = tables.Resolve(tables.AddView(view));
    push.tables.address = tables.Root();
    WorldPipeline particles;
    particles.formula = GXVK_FORMULA_PARTICLES;
    const VkPipeline pipeline = pipelines.Get(particles, targets);
    WorldPipeline vertices = particles;
    vertices.vertices = GxVBF_PCT;
    WorldPipeline building;
    Expect(pipeline && !pipelines.Get(vertices, targets) && !pipelines.Get(building, targets) && pipelines.Prepare(building), "particles have no vertices, and the others need some");

    const VkCommandBuffer commands = test.BeginPass();
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindIndexBuffer(commands, indices.buffer, indices.offset, VK_INDEX_TYPE_UINT16);
    vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, offsetof(WorldPush, spare), &push);
    vkCmdDrawIndexedIndirect(commands, tables.ParticleCommands(), (tables.Resolve(room.firstCommand) + 2) * sizeof(ParticleCommand), 4, sizeof(ParticleCommand));
    vkCmdEndRendering(commands);
    test.ReadBack();
    Expect(IsColor(test, 0, 200, 100, 0) && IsColor(test, 1, 100, 100, 100), "the particles of an emitter are quads, each with the colour of its age, and one without a style shows nothing");
    Expect(IsColor(test, 2, 100, 178, 0), "one in the fog");
    Expect(IsColor(test, 3, 150, 100, 0), "and one that is lit");
    pipelines.Destroy();
    tables.Destroy();
}

void CheckParticles(Test& test) {
    CheckStyles(test);
    CheckRoom(test);
    CheckPicture(test);
}
