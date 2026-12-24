// The ground of the newer maps (engine/graphics/device/vulkan/Ground.h): made-up chunks, drawn by our own programs and looked at.
#include "engine/graphics/device/vulkan/Ground.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <vector>
#include "tools/gx-vulkan-test/GroundScene.h"

using namespace GxVk;
using namespace GroundTest;

namespace {

/// What the layers above give together, as the programs mix them.
Color Mix(uint32_t layers, GroundMix mix) {
    float parts[GROUND_MAX_LAYERS] = {};
    float left = 1.0f;

    if (mix == GroundMix::Over) {
        for (uint32_t i = layers; i-- > 1;) {
            parts[i] = left * WEIGHTS[i] / 255.0f;
            left -= parts[i];
        }

        parts[0] = left;
    } else {
        for (uint32_t i = 1; i < layers; i++) {
            parts[i] = WEIGHTS[i] / 255.0f;
            left -= parts[i];
        }

        parts[0] = left;
    }

    // By the weights alone, all layers are as high.
    if (mix != GroundMix::Over) {
        float highest = 0.0f;

        for (uint32_t i = 0; i < layers; i++) {
            parts[i] *= mix == GroundMix::Heights ? LAYER_HEIGHTS[i] / 255.0f * 2.0f + 0.25f : 1.0f;
            highest = std::max(highest, parts[i]);
        }

        float sum = 0.0f;

        for (uint32_t i = 0; i < layers; i++) {
            parts[i] *= 1.0f - std::clamp(highest - parts[i], 0.0f, 1.0f);
            sum += parts[i];
        }

        for (float& part : parts) {
            part /= sum;
        }
    }

    float red = 0.0f;
    float green = 0.0f;
    float blue = 0.0f;

    for (uint32_t i = 0; i < layers; i++) {
        red += parts[i] * COLORS[i].red;
        green += parts[i] * COLORS[i].green;
        blue += parts[i] * COLORS[i].blue;
    }

    return { static_cast<int32_t>(red + 0.5f), static_cast<int32_t>(green + 0.5f), static_cast<int32_t>(blue + 0.5f) };
}

void CheckLayers(Test& test) {
    Scene scene(test);
    std::vector<uint32_t> all;
    const uint64_t empty = scene.m_ground.InUse().bytes;

    for (uint32_t i = 0; i < 12; i++) {
        static constexpr uint32_t LAYERS[4] = { 1, 4, 5, 8 };
        Source source(i, 500, 500 + i);
        source.mix = static_cast<GroundMix>(i / 4);

        for (uint32_t layer = 0; layer < LAYERS[i % 4]; layer++) {
            source.Add(scene.AddPicture(COLORS[layer], 0), WEIGHTS[layer]);
            source.layers.back().heights = scene.AddPicture({ 1, 2, 3 }, LAYER_HEIGHTS[layer]);
            source.layers.back().heightScale = 2.0f;
            source.layers.back().heightOffset = 0.25f;
        }

        scene.m_ground.ChunkMade(source.Chunk());
        all.push_back(i);
    }

    Expect(!empty && scene.m_ground.InUse().bytes, "the ground has no memory before its first chunk");
    const Camera camera = Camera::Above(500, 500);
    const std::span<const uint32_t> left = scene.Prepare(camera, all);
    Expect(left.size() == all.size() && scene.m_ground.LeftOut().noPipeline == all.size(), "chunks whose pipelines are not ready are given back to the caller");
    scene.EndFrame();
    static constexpr const char* WHAT[3] = { "1, 4, 5 and 8 layers over each other", "1, 4, 5 and 8 layers by their weights", "1, 4, 5 and 8 layers by their heights" };

    for (uint32_t mix = 0; mix < 3; mix++) {
        bool same = true;

        for (uint32_t i = 0; i < 4; i++) {
            const uint32_t drawn = scene.Show(Camera::Above(500, 500 + mix * 4 + i), all);
            static constexpr uint32_t LAYERS[4] = { 1, 4, 5, 8 };
            same &= drawn == all.size() && scene.Shows(MIDDLE, MIDDLE, Mix(LAYERS[i], static_cast<GroundMix>(mix)));
        }

        Expect(same, WHAT[mix]);
    }

    Source none(20, 510, 510);
    Source many(21, 510, 511);

    for (uint32_t i = 0; i <= GROUND_MAX_LAYERS; i++) {
        many.Add(scene.AddPicture(COLORS[0]));
    }

    scene.m_ground.ChunkMade(none.Chunk());
    scene.m_ground.ChunkMade(many.Chunk());
    const std::vector<uint32_t> odd = { 20, 21, 22, 4000 };
    const std::span<const uint32_t> refused = scene.Prepare(camera, odd);
    Expect(std::equal(refused.begin(), refused.end(), odd.begin(), odd.end()) && scene.m_ground.LeftOut().noLayers == 2 && scene.m_ground.LeftOut().noRoom == 2,
        "so are one without layers, one with nine, and those nobody told of");
    scene.EndFrame();
}

/// Where things lie on a chunk: its weights, its holes, its colors and its shadow, each with a side of its own.
/// The first layer shows between two that lie over each other, though their weights add up to 1 and more.
void CheckOverlap(Test& test) {
    Scene scene(test);
    static constexpr uint8_t OVERLAPS[2] = { 128, 153 };

    for (uint32_t i = 0; i < 2; i++) {
        Source source(i, 520, 520 + i);
        source.mix = GroundMix::Over;
        source.Add(scene.AddPicture(COLORS[0])).Add(scene.AddPicture(COLORS[1]), OVERLAPS[i]).Add(scene.AddPicture(COLORS[2]), OVERLAPS[i]);
        scene.m_ground.ChunkMade(source.Chunk());
    }

    bool same = true;

    for (uint32_t i = 0; i < 2; i++) {
        const float weight = OVERLAPS[i] / 255.0f;
        const float parts[3] = { (1.0f - weight) * (1.0f - weight), weight * (1.0f - weight), weight };
        const auto mixed = [&parts](int32_t Color::*channel) {
            return static_cast<int32_t>(parts[0] * static_cast<float>(COLORS[0].*channel) + parts[1] * static_cast<float>(COLORS[1].*channel) + parts[2] * static_cast<float>(COLORS[2].*channel) + 0.5f);
        };
        same &= scene.Show(Camera::Above(520, 520 + i), { 0, 1 }) == 2 && scene.Shows(MIDDLE, MIDDLE, { mixed(&Color::red), mixed(&Color::green), mixed(&Color::blue) });
    }

    Expect(same, "the first layer shows between two of half the weight and more over each other");
}

/// Four lamps over a chunk that falls by 100 yards. The three red ones are the nearest to its middle, a blue one to its highest border.
void CheckLamps(Test& test) {
    constexpr uint32_t ROW = 530;
    constexpr uint32_t AWAY = 200;
    Scene scene(test);
    LightGpu light = {};
    light.rule = GXVK_LIGHT_ADDED;
    light.ambient[0] = light.ambient[1] = light.ambient[2] = 0.5f;
    light.fogOffset = 1.0f;
    light.fogDensity = 1.0f;
    scene.SetLight(light);

    const auto lamp = [](float north, float height, uint32_t channel) {
        LocalLightGpu local = {};
        local.position[0] = -CHUNK / 2.0f + north;
        local.position[1] = -CHUNK / 2.0f;
        local.position[2] = height;
        local.color[channel] = 1.0f;
        local.attenuation[0] = 1.0f;
        return local;
    };

    scene.m_locals = { lamp(0.0f, 122.0f, 2), lamp(-1.0f, 60.0f, 0), lamp(0.0f, 60.0f, 0), lamp(1.0f, 60.0f, 0) };
    HTEXTURE const grey = scene.AddPicture({ 200, 200, 200 });
    Source slope(0, ROW, ROW);

    for (uint32_t i = 0; i < GROUND_HEIGHTS; i++) {
        slope.heights[i] = 100.0f - 12.5f * (static_cast<float>(i / 17) + (i % 17 > 8 ? 0.5f : 0.0f));
    }

    slope.Add(grey);
    Source other(1, ROW + AWAY, ROW);
    other.Add(grey);
    // It gives the first origin: the slope is moved to another one, and keeps its lamps.
    scene.m_ground.ChunkMade(other.Chunk());
    scene.m_ground.ChunkMade(slope.Chunk());
    scene.WaitForPipelines(Camera::Above(ROW + AWAY, ROW), std::array<uint32_t, 2>{ 0, 1 });
    const bool drawn = scene.Show(Camera::Above(ROW, ROW), { 0, 1 }) == 2 && scene.m_ground.InUse().origins == 2;
    Expect(drawn && scene.Shows(MIDDLE, 4, { 90, 90, 90 }) && scene.Shows(MIDDLE, SIDE - 8, { 255, 90, 90 }), "all of a steep chunk has the three lamps nearest to its middle");
}

void CheckPlaces(Test& test) {
    Scene scene(test);
    Source source(0, 40, 900);
    source.Add(scene.AddPicture(COLORS[0])).Add(scene.AddPicture(COLORS[1])).Add(scene.AddPicture(COLORS[3]));

    for (uint32_t i = 0; i < GROUND_SQUARE_BYTES; i++) {
        // The second layer in the east, the third in the south of the west.
        const bool east = i % GROUND_SQUARE_SIDE >= GROUND_SQUARE_SIDE / 2;
        source.weights[i] = east ? 255 : 0;
        source.weights[GROUND_SQUARE_BYTES + i] = !east && i / GROUND_SQUARE_SIDE >= GROUND_SQUARE_SIDE / 2 ? 255 : 0;
    }

    source.holes = 1ull << (2 * 8 + 5) | 1ull << (7 * 8);
    scene.m_ground.ChunkMade(source.Chunk());
    const Camera camera = Camera::Above(40, 900);
    // The back faces are those of the client's own ground.
    Expect(scene.Show(camera, { 0 }, VK_CULL_MODE_FRONT_BIT) == 1 && scene.Shows(40, 40, COLORS[0]) && scene.Shows(200, 40, COLORS[1]) && scene.Shows(40, 200, COLORS[3]),
        "the weights lie as the file has them, and the ground faces up");
    const Color background = { 0, 0, 255 };
    Expect(scene.Shows(5 * CELL + 16, 2 * CELL + 16, background) && scene.Shows(16, 7 * CELL + 16, background) && scene.CountBackground() == 2 * CELL * CELL, "holes lie as the file has them");
    scene.Show(camera, { 0 }, VK_CULL_MODE_BACK_BIT);
    Expect(scene.CountBackground() == SIDE * SIDE, "it has no other side");

    // A green middle, with more red in the north and more blue in the west: blue is first in memory.
    Source colored(1, 40, 901);
    colored.Add(scene.AddPicture({ 100, 100, 100 }));
    colored.colors.assign(GROUND_HEIGHTS, CImVector(0x20, 0x7F, 0xFF, 0xFF));
    scene.m_ground.ChunkMade(colored.Chunk());
    scene.Show(Camera::Above(40, 901), { 0, 1 });
    Expect(scene.Shows(MIDDLE, MIDDLE, { 200, 100, 25 }), "the red of a vertex is red, and a middle grey changes nothing");

    Source shadowed(2, 40, 902);
    shadowed.Add(scene.AddPicture({ 200, 100, 50 }));
    shadowed.bakedShadow.resize(GROUND_SQUARE_BYTES);

    for (uint32_t i = 0; i < GROUND_SQUARE_BYTES; i++) {
        shadowed.bakedShadow[i] = i / GROUND_SQUARE_SIDE < GROUND_SQUARE_SIDE / 2 ? 0 : 255;
    }

    // The sun, straight down.
    LightGpu light = {};
    light.rule = GXVK_LIGHT_TINTED;
    light.sunDirection[2] = -1.0f;
    std::fill_n(light.sunColor, 3, 0.5f);
    std::fill_n(light.ambient, 3, 0.25f);
    light.fogOffset = 1.0f;
    light.fogDensity = 1.0f;
    scene.m_ground.ChunkMade(shadowed.Chunk());
    scene.SetLight(light);
    scene.Show(Camera::Above(40, 902), { 2 });
    Expect(scene.Shows(MIDDLE, 40, { 55, 28, 14 }) && scene.Shows(MIDDLE, 200, { 155, 78, 39 }), "a baked shadow takes all of the sun and nothing else, in the north where the file has it");

    // On a slope of 60 degrees, in half of the fog.
    light.fogColor[1] = 1.0f;
    light.fogOffset = 0.5f;
    Source lit(3, 40, 903);
    lit.Add(scene.AddPicture({ 200, 100, 50 }));

    for (uint32_t i = 0; i < GROUND_HEIGHTS; i++) {
        lit.normals[i * 3] = 110;
        lit.normals[i * 3 + 2] = 64;
    }

    scene.m_ground.ChunkMade(lit.Chunk());
    scene.SetLight(light);
    scene.Show(Camera::Above(40, 903), { 3 });
    Expect(scene.Shows(MIDDLE, MIDDLE, { 50, 25 + 128, 13 }, 3), "the sun, the ambient light and the fog are on it");
}

/// Two halves, one red and one green, that change places.
void CheckMovement(Test& test) {
    Scene scene(test);
    Picture* const halves = scene.AddPicture();
    std::vector<uint8_t> texels;

    for (uint32_t i = 0; i < 16 * 16; i++) {
        const bool west = i % 16 < 8;
        texels.insert(texels.end(), { static_cast<uint8_t>(west ? 200 : 0), static_cast<uint8_t>(west ? 0 : 200), 0, 255 });
    }

    scene.Fill(*halves, 16, texels);

    for (uint32_t i = 0; i < 2; i++) {
        Source source(i, 64, 64 + i);
        source.Add(halves);
        // Once over the chunk.
        source.layers[0].scale = 8.0f;
        source.layers[0].movementY = i ? 0.25f : 0.0f;
        scene.m_ground.ChunkMade(source.Chunk());
    }

    const auto shows = [&](uint32_t chunk, bool swapped) {
        scene.Show(Camera::Above(64, 64 + chunk), { 0, 1 });
        const Color red = { 200, 0, 0 };
        const Color green = { 0, 200, 0 };
        return scene.Shows(64, 100, swapped ? green : red) && scene.Shows(192, 100, swapped ? red : green);
    };

    scene.m_time = 1000000.0;
    const bool before = shows(0, false) && shows(1, false);
    const uint32_t records = scene.m_ground.InUse().recordsWritten;
    // Two seconds, after ten days of play.
    scene.m_time += 2.0;
    Expect(before && shows(0, false) && shows(1, true), "a layer moves with the time, another stays");
    Expect(scene.m_ground.InUse().recordsWritten == records, "and no record is written for it");
}

void CheckPictures(Test& test) {
    Scene scene(test);
    Picture* const loading = scene.AddPicture();
    Picture* const shared = scene.AddPicture({ 90, 90, 90 });
    Source source(0, 100, 100);
    source.Add(shared).Add(loading, 255);
    scene.m_ground.ChunkMade(source.Chunk());
    Source other(1, 100, 101);
    other.Add(shared);
    scene.m_ground.ChunkMade(other.Chunk());
    const Camera camera = Camera::Above(100, 100);
    const uint32_t slots = test.bindless.RunSlotsLeft();
    const uint32_t both[2] = { 0, 1 };
    scene.WaitForPipelines(camera, both);
    const std::span<const uint32_t> left = scene.Prepare(camera, both);
    Expect(left.size() == 1 && left[0] == 0 && scene.m_ground.LeftOut().loading == 1 && test.bindless.RunSlotsLeft() == slots - GXVK_GROUND_SLOTS_FEW_LAYERS,
        "a chunk whose picture is loading waits, and takes no slots");
    scene.EndFrame();
    scene.Fill(*loading, { 10, 200, 30 });

    // The next marks come a quarter of a second after the last ones.
    Picture* const unseen = scene.AddPicture({ 1, 2, 3 });
    Source hidden(2, 100, 102);
    hidden.Add(unseen);
    scene.m_ground.ChunkMade(hidden.Chunk());
    const uint32_t shown = shared->shown;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    scene.Prepare(camera, both);
    scene.EndFrame();
    scene.Prepare(camera, both);
    scene.EndFrame();
    const uint32_t seen = shared->shown - shown;
    const bool hiddenStays = !unseen->asked;
    const uint32_t third[1] = { 2 };
    scene.Prepare(camera, third);
    scene.EndFrame();
    Expect(seen == 1 && hiddenStays && unseen->asked && unseen->shown == 1, "a picture is asked for once a view shows its chunk, and some times a second the ground says that it is shown");
    scene.m_ground.ChunkGone(2);
    Expect(scene.Show(camera, both) == 2 && scene.Shows(MIDDLE, MIDDLE, { 10, 200, 30 }), "it is drawn once the picture is there");

    // Another image, while the last draws may still run: the picture they read stays.
    const uint32_t records = scene.m_ground.InUse().recordsWritten;
    scene.Prepare(camera, both);
    scene.Draw();
    test.frames.Submit();
    scene.m_tables.EndFrame();
    scene.Fill(*loading, { 220, 30, 10 });
    scene.Prepare(camera, both);
    scene.Draw();
    test.ReadBack();
    scene.m_tables.EndFrame();
    Expect(scene.Shows(MIDDLE, MIDDLE, { 220, 30, 10 }) && scene.m_ground.InUse().recordsWritten == records + 1, "one that gets another image is drawn with it, and the chunk beside it keeps its record");
    scene.EndFrame();
    scene.Prepare(camera, both);
    scene.EndFrame();

    // No slots are left: as on a card with a small table.
    std::vector<VkDescriptorImageInfo> images(GXVK_GROUND_SLOTS_FEW_LAYERS, { VK_NULL_HANDLE, test.bindless.BlackView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });
    std::vector<uint32_t> runs;
    scene.m_ground.ChunkGone(0);
    scene.m_ground.ChunkGone(1);
    test.frames.Finish();

    while (const uint32_t run = test.bindless.AddRun(images)) {
        runs.push_back(run);
    }

    Expect(runs.size() == slots / GXVK_GROUND_SLOTS_FEW_LAYERS, "all the slots of the chunks that are gone came back");
    scene.m_ground.ChunkMade(source.Chunk());
    scene.m_ground.ChunkMade(other.Chunk());
    Expect(scene.Show(camera, both) == 0 && scene.m_ground.LeftOut().noSlots == 2 && scene.CountBackground() == SIDE * SIDE, "without slots a chunk is given back to the caller");
    test.bindless.RemoveRun(runs.back(), GXVK_GROUND_SLOTS_FEW_LAYERS);
    runs.pop_back();
    scene.Prepare(camera, both);
    const bool early = scene.m_ground.LeftOut().noSlots != 2;
    scene.EndFrame();
    Expect(!early && scene.Show(camera, both) == 1 && scene.Shows(MIDDLE, MIDDLE, { 220, 30, 10 }), "a run that is given back is taken once the card is done with it");

    for (uint32_t run : runs) {
        test.bindless.RemoveRun(run, GXVK_GROUND_SLOTS_FEW_LAYERS);
    }

    test.frames.Finish();
    Expect(scene.Show(camera, both) == 2, "and the other chunk is drawn with the next one");
}

/// Looks along the borders of chunks from all four sides, low over the ground.
void CheckBorders(Test& test, uint32_t firstRow, uint32_t firstColumn, const char* what) {
    Scene scene(test);
    HTEXTURE const grey[4] = { scene.AddPicture({ 90, 90, 0 }), scene.AddPicture({ 100, 90, 0 }), scene.AddPicture({ 90, 100, 0 }), scene.AddPicture({ 100, 100, 0 }) };
    std::vector<uint32_t> all;

    for (uint32_t i = 0; i < 16; i++) {
        // Both of two chunks are off, by two hundredths of a yard at most each.
        scene.m_ground.ChunkMade(MakeHills(i, firstRow + i / 4, firstColumn + i % 4, i / 4, i % 4, grey, 0.02f).Chunk());
        all.push_back(i);
    }

    constexpr float LOW = 0.35f;
    constexpr float HIGH = 0.93675f;
    const C3Vector ups[4] = { { LOW, 0.0f, HIGH }, { -LOW, 0.0f, HIGH }, { 0.0f, LOW, HIGH }, { 0.0f, -LOW, HIGH } };
    const C3Vector backs[4] = { { -HIGH, 0.0f, LOW }, { HIGH, 0.0f, LOW }, { 0.0f, -HIGH, LOW }, { 0.0f, HIGH, LOW } };
    const C3Vector rights[4] = { { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f } };
    uint32_t seen = 0;
    uint32_t pictures = 0;

    for (uint32_t side = 0; side < 4; side++) {
        for (uint32_t place = 0; place < 12; place++) {
            Camera camera = Camera::Above(firstRow + 2, firstColumn + 2);
            camera.right = rights[side];
            camera.up = ups[side];
            camera.back = backs[side];
            // Along the line between two rows for the first half, between two columns for the others.
            const float along = (static_cast<float>(place % 6) - 2.5f) * 5.0f;
            camera.point = place < 6 ? C3Vector{ 0.0f, along, 0.0f } : C3Vector{ along, 0.0f, 0.0f };
            camera.reach = place % 2 ? 1.5f : 6.0f;
            scene.Show(camera, all, VK_CULL_MODE_FRONT_BIT);
            seen += scene.CountBackground();
            pictures++;
        }
    }

    printf("  %u pictures of borders, %u pixels of background\n", pictures, seen);
    Expect(!seen, what);
}

/// The bytes of the vertices of a chunk, once the card has run what was recorded.
std::vector<uint8_t> ReadVertices(Scene& scene, uint32_t number) {
    constexpr uint32_t BYTES = GXVK_GROUND_VERTEX_ROOM * sizeof(GroundVertexGpu);
    Test& test = scene.m_test;
    Buffer back = test.context.CreateBuffer(BYTES, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Vertices");
    const VkBufferCopy region = { scene.m_ground.FirstVertex(number) * sizeof(GroundVertexGpu), 0, BYTES };
    vkCmdCopyBuffer(test.frames.Commands(), scene.m_ground.Vertices().handle, back.handle, 1, &region);
    test.frames.Finish();
    std::vector<uint8_t> bytes(back.mapped, back.mapped + BYTES);
    test.context.DestroyBuffer(back);
    return bytes;
}

/// A corner of a tile, with walls on two sides, seen after the camera has come from far away.
void CheckOrigin(Test& test) {
    constexpr uint32_t ROW = 160;
    constexpr uint32_t COLUMN = 175;
    const Camera camera = Camera::Above(ROW, COLUMN);
    std::vector<uint8_t> moved;
    std::vector<uint8_t> made;
    std::vector<uint8_t> movedPixels;
    C3Vector origin = { 0.0f, 0.0f, 0.0f };

    {
        Scene scene(test);
        scene.SetLight(MakeSun());
        HTEXTURE pictures[4];
        MakePictures(scene, pictures);
        // The first chunk gives the origin: another one, twenty tiles away.
        scene.m_ground.ChunkMade(MakeHills(1, ROW + 300, COLUMN + 100, 5, 5, pictures, 0.0f).Chunk());
        scene.m_ground.ChunkMade(MakeHills(0, ROW, COLUMN, 0, 0, pictures, 0.0f).Chunk());
        const uint32_t both[2] = { 0, 1 };
        // Its record and its blocks are there before the origin moves.
        scene.WaitForPipelines(Camera::Above(ROW + 300, COLUMN + 100), both);
        const uint32_t records = scene.m_ground.InUse().recordsWritten;
        const std::vector<uint8_t> before = ReadVertices(scene, 0);
        scene.Show(camera, both);
        movedPixels = scene.Pixels();
        moved = ReadVertices(scene, 0);
        origin = scene.m_ground.Origin();
        Expect(scene.m_ground.InUse().origins == 2 && before != moved && scene.m_ground.InUse().recordsWritten == records, "the origin follows the camera, and no record is written for it");
    }

    {
        Scene scene(test);
        scene.SetLight(MakeSun());
        HTEXTURE pictures[4];
        MakePictures(scene, pictures);
        const uint32_t row = static_cast<uint32_t>(std::lround((MapLine(0) - origin.x) / CHUNK));
        const uint32_t column = static_cast<uint32_t>(std::lround((MapLine(0) - origin.y) / CHUNK));
        scene.m_ground.ChunkMade(MakeHills(1, row, column, 5, 5, pictures, 0.0f).Chunk());
        scene.m_ground.ChunkMade(MakeHills(0, ROW, COLUMN, 0, 0, pictures, 0.0f).Chunk());
        Expect(scene.m_ground.Origin().x == origin.x && scene.m_ground.Origin().y == origin.y, "it is on a corner of the grid");
        // Without chunk 1, which may lie there too.
        scene.Show(camera, { 0 });
        made = ReadVertices(scene, 0);
        const uint32_t different = CountDifferent(movedPixels, scene.Pixels(), 0);
        printf("  %u pixels differ\n", different);
        Expect(!different, "the picture is the same as with a ground made around that origin");
    }

    Expect(moved == made, "the card gives the vertices the places the processor gives, to the bit");
}

/// The same ground in the middle of the map and near its corners.
void CheckFarPlaces(Test& test) {
    static constexpr uint32_t PLACES[4][2] = { { 512, 512 }, { 2, 1018 }, { 1018, 2 }, { 2, 2 } };
    std::vector<uint8_t> middle;
    uint32_t worst = 0;

    for (const uint32_t(&place)[2] : PLACES) {
        Scene scene(test);
        scene.SetLight(MakeSun());
        HTEXTURE pictures[4];
        MakePictures(scene, pictures);
        std::vector<uint32_t> all;

        for (uint32_t i = 0; i < 9; i++) {
            Source source = MakeHills(i, place[0] + i / 3, place[1] + i % 3, i / 3, i % 3, pictures, 0.0f);
            scene.m_ground.ChunkMade(source.Chunk());
            all.push_back(i);
        }

        Camera camera = Camera::Above(place[0] + 1, place[1] + 1);
        camera.reach = 4.0f;
        scene.Show(camera, all);

        if (middle.empty()) {
            middle = scene.Pixels();
        } else {
            const uint32_t different = CountDifferent(middle, scene.Pixels(), 8);
            printf("  row %u, column %u: %u of %u pixels are others by more than 8\n", place[0], place[1], different, SIDE * SIDE);
            worst = std::max(worst, different);
        }
    }

    Expect(worst < SIDE * SIDE / 100, "the ground near the corners of the map looks as in its middle");
}

/** Our programs behind blocks of other sizes, as others may have them; they say what they were told. */
class LargeBlocks final : public GroundPrograms {
    public:
    Sizes BlockSizes() const override { return { 2880 + 256, 848, 288, 0 }; }
    Found Find(Pipelines& pipelines, const GroundKind& kind) override { return kind.manyLayers ? Found() : this->m_own->Find(pipelines, kind); }

    void FillView(const GroundFrame& frame, std::span<uint8_t> to) const override {
        this->m_own->FillView(frame, to);
        this->m_eye = frame.eye;
        this->m_origin = frame.origin;
        this->m_look = frame.groundToView;
        this->m_lastLook = frame.lastGroundToView;
        this->m_fogs = frame.view.fogs.size() == 2 ? frame.view.fogs[0].weight : 0.0f;
        this->m_views++;
    }

    void FillLayers(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        this->m_own->FillLayers(frame, chunk, to);
        this->m_layers++;
        this->m_flat = chunk.heightScale[0] == 0.0f && chunk.heightOffset[0] == 1.0f;
    }

    void FillPlacement(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override { this->m_own->FillPlacement(frame, chunk, to); }
    std::array<float, 4> CornerRow(const C3Vector& origin, const GroundChunkValues& chunk) const override { return this->m_own->CornerRow(origin, chunk); }

    void FillPixelRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        this->m_own->FillPixelRecord(frame, chunk, blocks, to);
        this->m_screen = frame.screenPictures;
        this->m_addresses |= blocks.view | blocks.layers | blocks.placement;
    }

    void FillVertexRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        this->m_own->FillVertexRecord(frame, chunk, blocks, to);
    }

    mutable C3Vector m_eye = { 0.0f, 0.0f, 0.0f };
    mutable C3Vector m_origin = { 0.0f, 0.0f, 0.0f };
    mutable GroundMatrix m_look;
    mutable GroundMatrix m_lastLook;
    /// The weight of the first of the two fogs a scene has.
    mutable float m_fogs = 0.0f;
    /// The first layer of the last chunk has no height and shows all the same.
    mutable bool m_flat = false;
    mutable uint32_t m_views = 0;
    mutable uint32_t m_layers = 0;
    /// The bits any address had.
    mutable uint64_t m_addresses = 0;
    mutable std::array<uint32_t, GROUND_SCREEN_PICTURES> m_screen = {};

    private:
    std::unique_ptr<GroundPrograms> m_own = MakeOwnGroundPrograms();
};

void CheckPrograms(Test& test) {
    Scene scene(test);
    Source few(0, 300, 300);
    few.Add(scene.AddPicture({ 200, 40, 20 }));
    few.colors.assign(GROUND_HEIGHTS, CImVector(0x7F, 0x7F, 0x7F, 0x00));
    few.layers[0].heightOffset = 0.0f;
    Source many(1, 300, 301);

    for (const Color& color : COLORS) {
        many.Add(scene.AddPicture(color), 10);
    }

    scene.m_ground.ChunkMade(few.Chunk());
    scene.m_ground.ChunkMade(many.Chunk());
    const Camera camera = Camera::Above(300, 300);
    const uint32_t both[2] = { 0, 1 };
    scene.Show(Camera::Above(300, 301), both);
    const uint8_t* const pixel = test.Pixel(MIDDLE, MIDDLE);
    const Color drawnByOwn = { pixel[2], pixel[1], pixel[0] };
    const bool own = scene.Show(camera, both) == 2;
    const auto others = std::make_shared<LargeBlocks>();

    // In the middle of a submission: what it has begun with goes on.
    scene.Prepare(camera, both);
    scene.Draw();
    scene.m_ground.SetPrograms(others);
    scene.Prepare(camera, both);
    const bool kept = !others->m_views && scene.Draw() == 2;
    test.ReadBack();
    scene.m_tables.EndFrame();
    Expect(own && kept && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }), "other programs wait for the next submission");
    Expect(scene.Show(camera, both) == 2 && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }) && scene.m_ground.WhoDraws({ false, GroundMix::Weights }) == Ground::DrawnBy::Others,
        "then they draw, from blocks of their own sizes");
    scene.Show(Camera::Above(300, 301), both);
    Expect(scene.Shows(MIDDLE, MIDDLE, drawnByOwn) && scene.m_ground.WhoDraws({ true, GroundMix::Weights }) == Ground::DrawnBy::Own, "and a chunk they have no program for is drawn by ours");
    scene.Show(camera, both);
    Expect(others->m_addresses && others->m_addresses % 16 == 0, "their blocks are at multiples of 16");
    Expect(std::fabs(others->m_eye.x) <= CHUNK && std::fabs(others->m_eye.y) <= CHUNK, "the eye they get is near the origin of the ground");
    Expect(others->m_flat, "a layer that has neither a scale nor an offset for its heights has an offset of one");

    // The north west corner of the chunk, seen from above its middle: half a chunk to the left and up, a hundred yards away.
    const float x = MapLine(300) - others->m_origin.x;
    const float y = MapLine(300) - others->m_origin.y;
    const auto seen = [x, y](const GroundMatrix& look, uint32_t axis) { return x * look.m[axis] + y * look.m[4 + axis] + look.m[12 + axis]; };
    const auto close = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    Expect(close(seen(others->m_look, 0), -CHUNK / 2.0f) && close(seen(others->m_look, 1), CHUNK / 2.0f) && close(seen(others->m_look, 2), 100.0f) && others->m_look.m[3] == 0.0f
            && close(seen(others->m_lastLook, 1), CHUNK / 2.0f - 2.0f),
        "their matrix goes from the vertices to the view, and that of the last picture too");
    Expect(others->m_fogs == 0.75f, "they get the fogs of the view");

    const std::vector<uint8_t> bytes = ReadVertices(scene, 0);
    std::array<GroundVertexGpu, GXVK_GROUND_VERTICES> vertices;
    memcpy(vertices.data(), bytes.data(), sizeof(vertices));
    Expect(std::all_of(vertices.begin(), vertices.end(), [](const GroundVertexGpu& vertex) { return vertex.color == 0xFF7F7F7F; }), "the alpha of a vertex is one, whatever its color came with");

    const std::array<uint32_t, GROUND_SCREEN_PICTURES> slots = others->m_screen;
    const uint32_t records = scene.m_ground.InUse().recordsWritten;
    const uint32_t layers = others->m_layers;
    Picture* const mask = scene.AddPicture({ 255, 255, 255 });
    scene.m_ground.SetScreenPicture(GroundScreenPicture::ShadowMask, mask->image.view);
    scene.m_ground.SetScreenPicture(GroundScreenPicture::FogGrid, VK_NULL_HANDLE);
    scene.Show(camera, both);
    std::array<uint32_t, GROUND_SCREEN_PICTURES> sorted = slots;
    std::sort(sorted.begin(), sorted.end());
    Expect(sorted[0] && std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end() && scene.m_ground.InUse().recordsWritten == records,
        "each picture of the screen has a slot, and another image behind it writes no record");
    test.MakeTargets(SIDE, SIDE / 2);
    scene.Show(camera, both);
    Expect(others->m_layers == layers + 1 && others->m_screen == slots, "a new size of the screen writes the layers again, with the same slots");
    test.MakeTargets(SIDE, SIDE);
    scene.m_ground.SetPrograms(nullptr);
    Expect(scene.Show(camera, both) == 2, "ours come back");
    scene.m_ground.SetScreenPicture(GroundScreenPicture::ShadowMask, VK_NULL_HANDLE);
}

/// Copies the target to a buffer, for a picture that is not the last of its submission.
void Copy(Test& test, const Buffer& to) {
    const VkCommandBuffer commands = test.frames.Commands();
    Transition(commands, test.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy region = {};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { SIDE, SIDE, 1 };
    vkCmdCopyImageToBuffer(commands, test.color.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.handle, 1, &region);
}

void CheckTwoViews(Test& test) {
    Scene scene(test);
    scene.SetLight(MakeSun());
    HTEXTURE pictures[4];
    MakePictures(scene, pictures);
    std::vector<uint32_t> all;

    for (uint32_t i = 0; i < 4; i++) {
        scene.m_ground.ChunkMade(MakeHills(i, 200, 200 + i, 0, i, pictures, 0.0f).Chunk());
        all.push_back(i);
    }

    const Camera first = Camera::Above(200, 200);
    Camera second = Camera::Above(200, 202);
    // Its records are relative to another place, as those of a sun may be.
    second.origin.x += 50.0f;
    second.point.x -= 50.0f;
    second.reach = 30.0f;
    scene.Show(first, all);
    const std::vector<uint8_t> one = scene.Pixels();
    scene.Show(second, all);
    const std::vector<uint8_t> two = scene.Pixels();
    const std::span<const uint32_t> some(all.data(), 2);

    Buffer back = test.context.CreateBuffer(SIDE * SIDE * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "First view");
    scene.Prepare(first, some);
    scene.Draw();
    Copy(test, back);
    // It shows chunks the first one did not.
    scene.Prepare(second, all);
    scene.Draw();
    test.ReadBack();
    scene.m_tables.EndFrame();
    const std::vector<uint8_t> firstPixels(back.mapped, back.mapped + SIDE * SIDE * 4);
    Expect(one != two && firstPixels == one && scene.Pixels() == two, "two views of one submission are each as they are alone");
    test.context.DestroyBuffer(back);
}

/// As many as the farthest view shows, and the time of each step.
void CheckManyChunks(Test& test) {
    constexpr uint32_t ROWS = 64;
    constexpr uint32_t COLUMNS = 63;
    constexpr uint32_t COUNT = ROWS * COLUMNS;
    Scene scene(test);
    scene.SetLight(MakeSun());
    std::vector<HTEXTURE> pictures;

    for (uint32_t i = 0; i < 64; i++) {
        pictures.push_back(scene.AddPicture({ static_cast<int32_t>(60 + i * 2), 90, 0 }));
    }

    std::vector<uint32_t> all(COUNT);
    std::iota(all.begin(), all.end(), 0);
    double told = 0.0;
    uint32_t slots = 0;

    for (uint32_t i = 0; i < COUNT; i++) {
        HTEXTURE const four[4] = { pictures[i % 64], pictures[(i + 7) % 64], pictures[(i * 3 + 1) % 64], pictures[(i * 5 + 2) % 64] };
        Source source = MakeHills(i, 480 + i / COLUMNS, 480 + i % COLUMNS, i / COLUMNS, i % COLUMNS, four, 0.0f);
        source.bakedShadow.assign(GROUND_SQUARE_BYTES, 255);

        // One in eight has more than four layers.
        for (uint32_t layer = 0; layer < 4 && i % 8 == 0; layer++) {
            source.Add(pictures[(i + layer) % 64], 10);
        }

        slots += source.layers.size() > GXVK_GROUND_LAYERS_PER_SET ? GXVK_GROUND_SLOTS_MANY_LAYERS : GXVK_GROUND_SLOTS_FEW_LAYERS;
        const Clock::time_point start = Clock::now();
        // As the world does it: it expands the weights to this memory.
        const std::span<uint8_t> squares = scene.m_ground.Squares(static_cast<uint32_t>(source.layers.size()));
        std::copy(source.weights.begin(), source.weights.end(), squares.begin());
        GroundChunk chunk = source.Chunk();
        chunk.weights = squares.first(source.weights.size());
        scene.m_ground.ChunkMade(chunk);
        told += MillisecondsSince(start);

        // A tile in a frame.
        if (i % 256 == 255) {
            test.frames.Submit();
        }
    }

    const bool fits = test.bindless.RunSlotsLeft() >= slots;
    Camera camera = Camera::Above(480 + ROWS / 2, 480 + COLUMNS / 2);
    camera.reach = CHUNK * ROWS / 2.0f;
    const uint32_t one[1] = { 0 };
    const uint32_t few[1] = { 1 };
    scene.WaitForPipelines(camera, one);
    scene.WaitForPipelines(camera, few);
    Clock::time_point start = Clock::now();
    scene.Prepare(camera, all);
    const double written = MillisecondsSince(start);
    scene.EndFrame();
    double prepared = 0.0;
    double drawn = 0.0;
    double card = 0.0;
    uint32_t count = 0;
    constexpr uint32_t FRAMES = 20;

    for (uint32_t i = 0; i < FRAMES; i++) {
        start = Clock::now();
        scene.Prepare(camera, all);
        prepared += MillisecondsSince(start);
        const VkCommandBuffer commands = test.BeginPass();
        start = Clock::now();
        count = scene.m_ground.Draw(commands);
        drawn += MillisecondsSince(start);
        vkCmdEndRendering(commands);
        start = Clock::now();
        scene.EndFrame();
        card += MillisecondsSince(start);
    }

    const Ground::Use use = scene.m_ground.InUse();
    printf("  %u chunks: %.2f ms to make them (%.1f us each), %.2f ms for their records and slots, then in each frame %.3f ms to prepare, %.3f ms to draw, %.2f ms for the card and the wait\n",
        COUNT, told, told * 1000.0 / COUNT, written, prepared / FRAMES, drawn / FRAMES, card / FRAMES);
    printf("  %.1f MB of the card, %u slots of images, %u left\n", static_cast<double>(use.bytes) / (1024.0 * 1024.0), slots, use.slotsLeft);
    Expect(fits ? count == COUNT : count + scene.m_ground.LeftOut().noSlots == COUNT, "thousands of chunks are drawn, as many as have slots");

    // One gone and made again in every frame, as when the player walks.
    for (uint32_t i = 0; i < 600; i++) {
        HTEXTURE const four[4] = { pictures[1], pictures[2], pictures[3], pictures[4] };
        scene.m_ground.ChunkGone(i % 8 * 500);
        scene.m_ground.ChunkMade(MakeHills(i % 8 * 500, 480 + i % 8, 480, 0, 0, four, 0.0f).Chunk());
        scene.Prepare(camera, std::span(all).first(64));
        scene.Draw();
        test.frames.Submit();
        scene.m_tables.EndFrame();
    }

    test.frames.Finish();
    // Without slots for all of them some have no blocks yet.
    Expect((!fits || scene.m_ground.InUse().bytes == use.bytes) && scene.m_ground.InUse().places == use.places, "chunks that come and go take no more memory");

    for (uint32_t number : all) {
        scene.m_ground.ChunkGone(number);
    }

    test.frames.Finish();
    Expect(!scene.m_ground.InUse().places, "none has a place at the end");
}

/// A card whose table has room for the other pictures alone.
void CheckNoSlots(Test& test) {
    Scene scene(test);
    Source source(0, 100, 100);
    source.Add(scene.AddPicture({ 200, 40, 20 }));
    scene.m_ground.ChunkMade(source.Chunk());
    Expect(scene.Show(Camera::Above(100, 100), { 0 }) == 0 && scene.m_ground.LeftOut().noSlots == 1 && scene.CountBackground() == SIDE * SIDE, "without any slots every chunk is given back to the caller");
}

/// What the world does beside walking: it goes away, and the device with it.
void CheckLeaving(Test& test) {
    Scene scene(test);
    Source source(0, 100, 100);
    source.Add(scene.AddPicture({ 200, 40, 20 })).Add(scene.AddPicture({ 10, 200, 30 }), 0);
    source.holes = 1;
    scene.m_ground.ChunkMade(source.Chunk());
    Source second(1, 100, 101);
    second.Add(scene.AddPicture({ 1, 2, 3 }));
    second.number = UINT32_MAX;
    scene.m_ground.ChunkMade(second.Chunk());
    const Camera camera = Camera::Above(100, 100);
    const uint32_t generation = scene.m_ground.Generation();
    const auto shows = [&] { return scene.Show(camera, { 0 }) == 1 && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }); };
    const std::vector<uint32_t> odd = { 0, UINT32_MAX, 7 };
    scene.WaitForPipelines(camera, odd);
    const std::span<const uint32_t> left = scene.Prepare(camera, odd);
    Expect(left.size() == 2 && left[0] == UINT32_MAX && left[1] == 7, "a chunk whose number is none is not kept");
    // What was given back may be asked for again.
    Expect(scene.Prepare(camera, left).size() == 2 && !scene.m_ground.Kept(), "the list of the last call may be that of the next one");
    scene.EndFrame();

    // As when something between the two needs an answer of the card.
    scene.Prepare(camera, std::array<uint32_t, 1>{ 0 });
    const uint32_t kept = scene.m_ground.Kept();
    test.frames.Submit();
    const uint32_t late = scene.Draw();
    test.ReadBack();
    scene.m_tables.EndFrame();
    Expect(kept == 1 && !late && scene.CountBackground() == SIDE * SIDE, "nothing is drawn in another submission than it was prepared in");
    Expect(shows(), "and the next view is drawn");

    // The draws read what is let go here.
    scene.Prepare(camera, std::array<uint32_t, 1>{ 0 });
    scene.Draw();
    scene.m_ground.Clear();
    const bool empty = !scene.m_ground.InUse().bytes && !scene.m_ground.InUse().places && !scene.m_ground.Kept();
    // In the same submission.
    scene.m_ground.ChunkMade(source.Chunk());
    test.ReadBack();
    scene.m_tables.EndFrame();
    Expect(empty && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }), "a ground that is cleared has no memory, and what was drawn before is there");
    Expect(shows() && scene.m_ground.Generation() == generation, "a chunk told of since is drawn");

    const Clock::time_point now = Clock::now();
    scene.m_ground.Update(now);
    scene.m_ground.ChunkGone(0);
    scene.m_ground.Update(now + std::chrono::seconds(20));
    scene.m_ground.Update(now + std::chrono::seconds(29));
    const bool waits = scene.m_ground.InUse().bytes != 0;
    scene.m_ground.Update(now + std::chrono::seconds(30));
    Expect(waits && !scene.m_ground.InUse().bytes, "the memory goes some seconds after the last chunk");
    scene.m_ground.ChunkMade(source.Chunk());
    Expect(shows(), "and comes back with the next one");

    scene.m_ground.Destroy();
    scene.m_ground.ChunkMade(source.Chunk());
    scene.MakeGround();
    const bool lost = scene.m_ground.Generation() != generation && scene.Prepare(camera, std::array<uint32_t, 1>{ 0 }).size() == 1;
    scene.EndFrame();
    scene.m_ground.ChunkMade(source.Chunk());
    Expect(lost && shows(), "with another device the ground says that it forgot, and is told again");
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/// A card that has no memory for a while, for one thing after the other.
void CheckRefusals(Test& test) {
    std::string refused;
    uint32_t refusals = 0;
    test.context.m_refuses = [&refused, &refusals](const char* name) {
        const bool refuses = refused == name;
        refusals += refuses;
        return refuses;
    };

    for (const char* name : { "Ground zeros", "Ground vertices", "Ground indices", "Ground pixel records", "Ground vertex records", "Ground weights", "Ground view", "Ground blocks" }) {
        Scene scene(test);
        Source source(0, 100, 100);
        source.Add(scene.AddPicture({ 200, 40, 20 })).Add(scene.AddPicture({ 10, 200, 30 }), 0);
        const Camera camera = Camera::Above(100, 100);
        refused = name;
        refusals = 0;

        // Often enough to use up what each of them would leave behind.
        for (uint32_t i = 0; i < 40; i++) {
            scene.m_ground.ChunkMade(source.Chunk());
            source.number = 1;
            scene.m_ground.ChunkMade(source.Chunk());
            source.number = 0;
            scene.Prepare(camera, std::array<uint32_t, 2>{ 0, 1 });
            scene.EndFrame();
        }

        const uint32_t asked = refusals;
        const bool none = !scene.Show(camera, { 0 }) && scene.CountBackground() == SIDE * SIDE && scene.m_ground.LeftOut().noRoom == 1;
        refused.clear();
        scene.m_ground.ChunkMade(source.Chunk());
        scene.WaitForPipelines(camera, std::array<uint32_t, 1>{ 0 });
        printf("  without %s\n", name);
        Expect(asked && asked <= 41 && none, "a chunk is given back, and the memory asked for once in a submission");
        Expect(scene.Show(camera, { 0 }) == 1 && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }), "and is drawn once there is memory");
    }

    {
        // One of the two arrays of records alone cannot grow.
        constexpr uint32_t FULL = 1024;
        Scene scene(test);
        HTEXTURE const picture = scene.AddPicture({ 200, 40, 20 });

        const auto make = [&](uint32_t number) {
            Source source(number, 100 + number / 512, 100 + number % 512);
            source.Add(picture);
            scene.m_ground.ChunkMade(source.Chunk());
        };

        for (uint32_t i = 0; i < FULL; i++) {
            make(i);
        }

        const Camera camera = Camera::Above(100, 100);
        const Camera later = Camera::Above(102, 100);
        bool stays = scene.WaitForPipelines(camera, std::array<uint32_t, 1>{ 0 });
        refused = "Ground vertex records";

        for (uint32_t i = 0; i < 40; i++) {
            make(FULL);
            stays &= scene.Show(camera, { 0, FULL }) == 1 && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 });
        }

        refused.clear();
        make(FULL);
        Expect(stays && scene.Show(later, { 0, FULL }) == 2 && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }), "the ground there is stays while its records cannot grow, and grows later");
    }

    {
        // More of them than a page has squares, and none is free again when the next one asks: the card is not done with that submission.
        Scene scene(test);
        refused = "Ground weights";
        Source source(0, 100, 100);
        source.Add(scene.AddPicture({ 200, 40, 20 })).Add(scene.AddPicture({ 10, 200, 30 }), 0);

        for (uint32_t i = 0; i < 600; i++) {
            source.number = i;
            scene.m_ground.ChunkMade(source.Chunk());
        }

        test.frames.Submit();
        refused.clear();
        scene.m_ground.ChunkMade(source.Chunk());
        const Camera camera = Camera::Above(100, 100);
        scene.WaitForPipelines(camera, std::array<uint32_t, 1>{ 599 });
        Expect(scene.Show(camera, { 0, 599 }) == 1 && scene.Shows(MIDDLE, MIDDLE, { 200, 40, 20 }), "hundreds that found no page of weights leave no hole in their numbers");
    }

    test.context.m_refuses = nullptr;
}

/// A driver that refuses the long table of images.
void CheckShortTable() {
    Context context;
    Frames frames;
    Bindless bindless;
    bool made = context.Create() && frames.Create(context);
    context.m_refuses = [](const char* name) { return !strcmp(name, "Runs of images"); };
    made = made && bindless.Create(context, frames);
    Expect(made && !bindless.RunSlotsLeft() && bindless.Layout() && bindless.RecordsLayout(), "without a table for runs there is one for the other pictures");
    bindless.Destroy();
    frames.Destroy();
    context.Destroy();
}
#endif

} // namespace

void CheckGround(Test& test) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckShortTable();
#endif
    const uint32_t slots = test.bindless.RunSlotsLeft();

    if (!slots) {
        CheckNoSlots(test);
        return;
    }

    CheckLayers(test);
    CheckOverlap(test);
    CheckLamps(test);
    CheckPlaces(test);
    CheckMovement(test);
    CheckPictures(test);
    CheckBorders(test, 14, 14, "no background is seen between two tiles");
    CheckBorders(test, 6, 6, "nor between two chunks of a tile");
    CheckOrigin(test);
    CheckFarPlaces(test);
    CheckPrograms(test);
    CheckTwoViews(test);
    CheckManyChunks(test);
    CheckLeaving(test);
#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckRefusals(test);
#endif
    Expect(test.bindless.RunSlotsLeft() == slots, "all slots came back");
}
