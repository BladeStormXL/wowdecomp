// The checks of the ground's programs and blocks that need no file and no graphics device. The places of the numbers
// are written here a second time, as bytes from the start of a block, so that a row moved in the library is seen.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <spirv/unified1/spirv.hpp11>
#include <thread>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: ground: %s\n", what);
    }
}

constexpr size_t ROW = 16;
constexpr std::byte UNTOUCHED{ 0xA5 };

float FloatAt(const Bytes& bytes, size_t row, size_t number) {
    float value = 0.0f;
    std::memcpy(&value, bytes.data() + row * ROW + number * sizeof(float), sizeof(value));
    return value;
}

uint32_t WordAt(const Bytes& bytes, size_t at) {
    uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

uint64_t AddressAt(const Bytes& bytes, size_t at) {
    uint64_t value = 0;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

bool RowIs(const Bytes& bytes, size_t row, float x, float y, float z, float w) {
    return FloatAt(bytes, row, 0) == x && FloatAt(bytes, row, 1) == y && FloatAt(bytes, row, 2) == z && FloatAt(bytes, row, 3) == w;
}

bool Near(float a, float b) {
    return std::fabs(a - b) <= 1.0e-5f * std::max(1.0f, std::fabs(b));
}

bool RowsAreZero(const Bytes& bytes, size_t first, size_t last) {
    for (size_t at = first * ROW; at < (last + 1) * ROW; at++) {
        if (bytes[at] != std::byte{ 0 }) {
            return false;
        }
    }

    return true;
}

/// A view from (10, 20, 30) that looks along the world's x: right is -y, up is z, forward is x.
GroundMatrix LookAlongX() {
    GroundMatrix matrix;
    matrix.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 20.0f, -30.0f, -10.0f, 1.0f };
    return matrix;
}

GroundFrame SomeFrame() {
    GroundFrame frame;
    frame.groundToView = LookAlongX();
    frame.viewToClip.m = { 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 2.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.25f, 1.0f, 0.0f, 0.0f, -0.5f, 0.0f };
    frame.width = 800;
    frame.height = 400;
    frame.origin = { 100.0f, 200.0f, 0.0f };
    frame.light.sunDirection = { 0.0f, 0.6f, -0.8f };
    frame.light.sunColour = { 0.5f, 0.25f, 0.125f };
    frame.light.skyAmbient = { 0.1f, 0.2f, 0.3f };
    frame.light.horizonAmbient = { 0.4f, 0.5f, 0.6f };
    frame.light.groundAmbient = { 0.7f, 0.8f, 0.9f };
    frame.light.highlightColour = { 0.25f, 0.5f, 0.75f };
    frame.light.highlightStrength = 0.375f;
    frame.shadowMask = 3;
    frame.light0 = 4;
    frame.light1 = 5;
    frame.reflection = 6;
    frame.fogGrid = 7;
    frame.layerSampler = 8;
    frame.clampSampler = 9;
    return frame;
}

GroundChunk SomeChunk() {
    GroundChunk chunk;
    chunk.corner = { 133.0f, 266.0f, 12.0f };
    chunk.layers = 6;
    chunk.repeats = { 8.0f, 4.0f, 2.0f, 1.0f, 8.0f, 4.0f, 2.0f, 1.0f };
    chunk.heightScale = { 0.5f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 7.5f };
    chunk.heightOffset = { 0.25f, 1.25f, 2.25f, 3.25f, 4.25f, 5.25f, 6.25f, 7.25f };
    chunk.shift[1] = { 0.5f, 0.75f };
    chunk.pictures = 40;
    return chunk;
}

GroundFog SomeFog() {
    GroundFog fog;
    fog.weight = 3.0f;
    fog.start = 5.0f;
    fog.end = 1500.0f;
    fog.density = 0.003f;
    fog.offset = 2.0f;
    fog.height = 50.0f;
    fog.heightRange = 0.01f;
    fog.heightDensity = 0.0015f;
    fog.heightSlack = 0.5f;
    fog.nearColour = { 0.11f, 0.12f, 0.13f };
    fog.farColour = { 0.21f, 0.22f, 0.23f };
    fog.lowNearColour = { 0.31f, 0.32f, 0.33f };
    fog.lowFarColour = { 0.41f, 0.42f, 0.43f };
    fog.colourStart = 7.0f;
    fog.colourDistance = 2000.0f;
    fog.sunCone = 0.9f;
    fog.sunColour = { 0.51f, 0.52f, 0.53f };
    fog.sunStrength = 0.6f;
    fog.heightCurve = { 0.1f, 0.2f, 0.3f, 0.4f };
    fog.endCurve = { 0.5f, 0.6f, 0.7f, 0.8f };
    fog.endLowCurve = { 0.9f, 1.0f, 1.1f, 1.2f };
    fog.endFar = 900.0f;
    fog.endNear = 300.0f;
    fog.endShare = 0.25f;
    return fog;
}

/// A fill into memory of exactly the size, with marked bytes after it that must stay as they are.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    constexpr size_t GUARD = 32;
    Bytes bytes(size + GUARD, UNTOUCHED);
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);

    for (size_t at = size; at < bytes.size(); at++) {
        if (bytes[at] != UNTOUCHED) {
            Expect(false, "a fill wrote past its size");
            break;
        }
    }

    bytes.resize(size);
    return bytes;
}

/// Memory one byte short is refused and left as it was.
template <typename Fill>
void CheckRefused(size_t size, const Fill& fill, const char* what) {
    Bytes bytes(size - 1, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(bytes)), what);

    for (std::byte byte : bytes) {
        if (byte != UNTOUCHED) {
            Expect(false, "a refused fill wrote");
            break;
        }
    }

    Expect(!fill(std::span<std::byte>()), what);
}

void CheckChoice() {
    GroundPrograms programs;
    GroundKind kind;

    kind.layers = 4;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen, "four layers are chosen");
    Expect(programs.vertex == GroundProgram{ "terrain", 0, Stage::Vertex }, "the vertex program of four layers");
    Expect(programs.pixel == GroundProgram{ "terrain", 360, Stage::Pixel }, "the pixel program of four layers");

    kind.layers = 1;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 360, "one layer takes the program of four");

    kind.layers = 5;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 416 && programs.vertex.entry == 0, "five layers");

    kind.layers = 8;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 416, "eight layers");

    kind.mix = GroundMix::Weights;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 400, "eight layers without heights");
    kind.layers = 4;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 344, "four layers without heights");

    kind.mix = GroundMix::Over;
    kind.shadowMask = false;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 0, "the plainest program");
    kind.shadowMask = true;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.pixel.entry == 336, "the plainest program with the mask");

    GroundPrograms again;
    Expect(ChooseGroundPrograms(kind, again) == GroundChoice::Chosen && again == programs, "the same kind gives the same programs");

    kind = {};
    kind.layers = 0;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::LayerCount && programs == GroundPrograms(), "no layer is not chosen");
    kind.layers = 9;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::LayerCount, "nine layers are not chosen");

    kind = {};
    kind.reflects = true;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Reflection && programs == GroundPrograms(), "a reflecting layer is not chosen");
    kind = {};
    kind.colourGrading = true;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::ColourGrading, "a colour table is not chosen");
    kind = {};
    kind.prepass = true;
    Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen && programs.vertex.container == "prepassterrain", "the prepass has its own file");
}

void CheckSizes() {
    const GroundFrame frame = SomeFrame();
    const GroundChunk chunk = SomeChunk();

    Expect(GROUND_LAYERS_BYTES == 53 * ROW && GROUND_PLACEMENT_BYTES == 18 * ROW && GROUND_FOG_CHOICE_BYTES == 5 * ROW, "the sizes of the chunk's blocks");
    Expect(GROUND_SCENE_BYTES == 180 * ROW && GROUND_EXTRA_LIGHT_BYTES == 2 * ROW && GROUND_LIGHT_BYTES == 11 * ROW, "the sizes of the frame's blocks");
    Expect(GROUND_VERTEX_PLACE_BYTES == 11 * ROW && GROUND_PROJECTION_BYTES == 16 * ROW && RECORD_BYTES == 576, "the sizes of the vertex blocks and of a record");
    Expect(GROUND_PLACEMENT_ORIGIN_OFFSET == ROW && GROUND_PLACEMENT_ORIGIN_BYTES == ROW, "the place of the origin's row");

    CheckRefused(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(frame, chunk, to); }, "short layers");
    CheckRefused(GROUND_PLACEMENT_BYTES, [&](std::span<std::byte> to) { return FillGroundPlacement(frame, chunk, to); }, "short placement");
    CheckRefused(GROUND_PLACEMENT_ORIGIN_BYTES, [&](std::span<std::byte> to) { return FillGroundPlacementOrigin(frame.origin, chunk.corner, to); }, "short origin row");
    CheckRefused(GROUND_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGroundFogChoice(frame, to); }, "short fog choice");
    CheckRefused(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "short scene");
    CheckRefused(GROUND_EXTRA_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundExtraLight(frame, to); }, "short extra light");
    CheckRefused(GROUND_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundLight(frame, to); }, "short light");
    CheckRefused(GROUND_VERTEX_PLACE_BYTES, [&](std::span<std::byte> to) { return FillGroundVertexPlace(frame, true, to); }, "short vertex place");
    CheckRefused(GROUND_PROJECTION_BYTES, [&](std::span<std::byte> to) { return FillGroundProjection(frame, to); }, "short projection");
    CheckRefused(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGroundPixelRecord(frame, chunk, {}, to); }, "short pixel record");
    CheckRefused(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGroundVertexRecord(frame, {}, to); }, "short vertex record");
}

void CheckChunkBlocks() {
    const GroundFrame frame = SomeFrame();
    const GroundChunk chunk = SomeChunk();
    const float side = 100.0f / 3.0f;

    const Bytes layers = Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(frame, chunk, to); }, "layers");

    for (size_t row = 0; row < 4; row++) {
        Expect(RowIs(layers, row, 1.0f, 1.0f, 1.0f, 1.0f), "every layer is an ordinary one");
    }

    Expect(RowsAreZero(layers, 4, 4), "layers: row 4 is empty");
    Expect(RowIs(layers, 5, 0.5f, 1.5f, 2.5f, 3.5f) && RowIs(layers, 6, 4.5f, 5.5f, 0.0f, 0.0f) && RowsAreZero(layers, 7, 8), "the height scales, one number a layer");
    Expect(RowIs(layers, 9, 0.25f, 1.25f, 2.25f, 3.25f) && RowIs(layers, 10, 4.25f, 5.25f, 1.0f, 1.0f), "the height offsets, 1 for the layers a chunk has not");
    Expect(RowIs(layers, 11, 1.0f, 1.0f, 1.0f, 1.0f) && RowIs(layers, 12, 1.0f, 1.0f, 1.0f, 1.0f), "the height offsets of the sets a chunk has not");
    Expect(RowIs(layers, 13, -8.0f / side, -8.0f / side, 0.0f, 0.0f) && RowIs(layers, 14, -4.0f / side, -4.0f / side, 0.0f, 0.0f), "the repeats of layers 0 and 1");
    Expect(RowIs(layers, 18, -4.0f / side, -4.0f / side, 0.0f, 0.0f) && RowsAreZero(layers, 19, 28), "the repeats of layer 5, none after it");
    Expect(RowIs(layers, 29, 0.0f, 0.0f, 20.0f, 0.0f), "no baked shadow, no colour table");
    Expect(RowIs(layers, 30, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f) && RowIs(layers, 31, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f), "the size of the screen");
    Expect(RowsAreZero(layers, 32, 51) && RowIs(layers, 52, 0.0f, 0.0f, 1.0f, 1.0f), "the last rows of the layers");

    // The layers do not know the origin.
    GroundFrame moved = frame;
    moved.origin = { -4000.0f, 9000.0f, 55.0f };
    Expect(layers == Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(moved, chunk, to); }, "layers"), "the layers do not change with the origin");

    GroundChunk baked = chunk;
    baked.bakedShadow = true;
    Expect(FloatAt(Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(frame, baked, to); }, "layers"), 29, 0) == 1.0f, "a baked shadow is switched on");

    const Bytes placement = Filled(GROUND_PLACEMENT_BYTES, [&](std::span<std::byte> to) { return FillGroundPlacement(frame, chunk, to); }, "placement");
    Expect(RowIs(placement, 0, -1.0f / side, -1.0f / side, 0.0f, 0.0f), "the weights cover the chunk once");
    Expect(RowIs(placement, 1, 33.0f, 66.0f, 0.0f, 0.0f), "the corner minus the origin");
    Expect(RowsAreZero(placement, 2, 2) && RowIs(placement, 3, 0.5f, 0.75f, 0.0f, 0.0f) && RowsAreZero(placement, 4, 17), "the shift of layer 1 alone");

    // Only the row of the origin changes with it, and the small function writes the same row.
    const Bytes placementMoved = Filled(GROUND_PLACEMENT_BYTES, [&](std::span<std::byte> to) { return FillGroundPlacement(moved, chunk, to); }, "placement");
    bool othersSame = true;

    for (size_t at = 0; at < placement.size(); at++) {
        const bool inRow = at >= GROUND_PLACEMENT_ORIGIN_OFFSET && at < GROUND_PLACEMENT_ORIGIN_OFFSET + GROUND_PLACEMENT_ORIGIN_BYTES;
        othersSame = othersSame && (inRow || placement[at] == placementMoved[at]);
    }

    Expect(othersSame, "the origin changes one row of the placement");
    Expect(RowIs(placementMoved, 1, 4133.0f, -8734.0f, 0.0f, 0.0f), "the corner minus the moved origin");

    const Bytes row = Filled(GROUND_PLACEMENT_ORIGIN_BYTES, [&](std::span<std::byte> to) { return FillGroundPlacementOrigin(moved.origin, chunk.corner, to); }, "origin row");
    Expect(std::memcmp(row.data(), placementMoved.data() + GROUND_PLACEMENT_ORIGIN_OFFSET, GROUND_PLACEMENT_ORIGIN_BYTES) == 0, "the row of the origin written alone is the block's");
}

void CheckFrameBlocks() {
    GroundFrame frame = SomeFrame();
    const GroundFog fogs[2] = { SomeFog(), GroundFog() };
    frame.fogs = fogs;

    const Bytes scene = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(RowIs(scene, 0, 5.0f, 1500.0f, 0.003f, 2.0f) && RowsAreZero(scene, 1, 1), "fog: range");
    // Up is the view's y; the eye is at height 30 and the plane at 50.
    Expect(RowIs(scene, 2, 0.0f, 1.0f, 0.0f, -20.0f), "fog: the plane of the height in view space");
    Expect(RowIs(scene, 3, 0.11f, 0.12f, 0.13f, 0.01f) && RowIs(scene, 4, 0.0015f, 0.21f, 0.22f, 0.23f), "fog: near colour, band, low density, far colour");
    Expect(RowIs(scene, 5, 0.9f, 0.51f, 0.52f, 0.53f) && RowIs(scene, 6, 0.31f, 0.32f, 0.33f, 2000.0f) && RowIs(scene, 7, 0.6f, 0.0f, 0.0f, 0.0f), "fog: sun cone and colour, low near colour, sun strength");
    // The sun travels (0, 0.6, -0.8) in the world: (-0.6, -0.8, 0) in view space; the fog wants the way to the sun.
    Expect(RowIs(scene, 8, 0.6f, 0.8f, 0.0f, 0.5f), "fog: toward the sun, in view space");
    Expect(RowIs(scene, 9, 0.1f, 0.2f, 0.3f, 0.4f) && RowIs(scene, 10, 0.5f, 0.6f, 0.7f, 0.8f) && RowIs(scene, 11, 0.9f, 1.0f, 1.1f, 1.2f), "fog: the three curves");
    Expect(RowIs(scene, 12, 900.0f, 300.0f, 0.25f, 0.75f) && RowIs(scene, 13, 0.41f, 0.42f, 0.43f, 7.0f), "fog: end fog, weight brought to a sum of 1, low far colour");
    Expect(FloatAt(scene, 14 + 12, 3) == 0.25f, "the second fog's weight");
    Expect(RowsAreZero(scene, 28, 167), "the fogs a frame has not are empty");
    Expect(RowIs(scene, 168, 1000.0f, 0.0f, 0.0f, 0.0f), "the fogs are on");
    Expect(RowIs(scene, 169, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f) && RowIs(scene, 170, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f), "scene: the size of the screen");
    Expect(RowsAreZero(scene, 171, 172) && RowIs(scene, 173, 0.0f, 1.0f, 0.0f, 0.0f) && RowsAreZero(scene, 174, 177), "scene: up in view space");
    Expect(RowIs(scene, 178, 1.0f, 0.0f, 1.0f, 0.0f) && RowIs(scene, 179, 0.0f, 1.0f, 0.0f, 0.0f), "scene: the volume of lights keeps its formulas whole");

    frame.light.linear = true;
    Expect(FloatAt(Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene"), 172, 1) == 1.0f, "linear light is switched on");
    frame.light.linear = false;

    const Bytes choice = Filled(GROUND_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGroundFogChoice(frame, to); }, "fog choice");
    Expect(RowsAreZero(choice, 0, 2) && RowIs(choice, 3, 1.0f, 0.0f, 0.0f, 2.0f) && RowsAreZero(choice, 4, 4), "two fogs are mixed");

    const Bytes light = Filled(GROUND_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundLight(frame, to); }, "light");
    Expect(RowIs(light, 0, 0.1f, 0.2f, 0.3f, 0.0f) && RowIs(light, 1, 0.4f, 0.5f, 0.6f, 0.0f) && RowIs(light, 2, 0.7f, 0.8f, 0.9f, 0.0f), "the three ambient colours");
    Expect(RowIs(light, 3, -0.6f, -0.8f, 0.0f, 0.0f) && RowsAreZero(light, 4, 5), "the sun's way in view space, no fade");
    Expect(RowIs(light, 6, 0.5f, 0.25f, 0.125f, 0.0f) && RowIs(light, 7, 0.25f, 0.5f, 0.75f, 0.0f) && RowIs(light, 8, 0.0f, 0.375f, 0.0f, 0.0f), "sun colour, highlight");
    Expect(RowsAreZero(light, 9, 9) && RowIs(light, 10, 0.0f, 1.0f, 0.0f, 0.0f), "light: up in view space");

    Bytes extra = Filled(GROUND_EXTRA_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundExtraLight(frame, to); }, "extra light");
    Expect(RowsAreZero(extra, 0, 1), "the extra light is dark");

    const Bytes place = Filled(GROUND_VERTEX_PLACE_BYTES, [&](std::span<std::byte> to) { return FillGroundVertexPlace(frame, true, to); }, "vertex place");
    // The matrix starts from the space of the vertices already: it goes in as it is, whatever the origin.
    Expect(RowIs(place, 0, 0.0f, -1.0f, 0.0f, 20.0f) && RowIs(place, 1, 0.0f, 0.0f, 1.0f, -30.0f) && RowIs(place, 2, 1.0f, 0.0f, 0.0f, -10.0f), "from a vertex to view space, the matrix as given");
    Expect(RowIs(place, 3, 0.0f, 0.0f, 0.0f, 1.0f) && RowIs(place, 4, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(place, 5, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(place, 6, 0.0f, 0.0f, 1.0f, 0.0f), "the rows after the three");
    Expect(RowIs(place, 8, 0.0f, 0.0f, 1.0e6f, 0.0f) && RowIs(place, 9, 1.0f, 0.0f, 0.0f, 0.0f) && RowsAreZero(place, 10, 10), "heights are not moved, colours are read");
    Expect(FloatAt(Filled(GROUND_VERTEX_PLACE_BYTES, [&](std::span<std::byte> to) { return FillGroundVertexPlace(frame, false, to); }, "vertex place"), 9, 0) == 0.0f, "no vertex colours");

    const Bytes projection = Filled(GROUND_PROJECTION_BYTES, [&](std::span<std::byte> to) { return FillGroundProjection(frame, to); }, "projection");
    Expect(RowIs(projection, 0, 1.5f, 0.0f, 0.0f, 0.0f) && RowIs(projection, 1, 0.0f, 2.5f, 0.0f, 0.0f), "projection: x and y");
    Expect(RowIs(projection, 2, 0.0f, 0.0f, 1.25f, -0.5f) && RowIs(projection, 3, 0.0f, 0.0f, 1.0f, 0.0f) && RowsAreZero(projection, 4, 15), "projection: depth and w");
}

void CheckRecords() {
    const GroundFrame frame = SomeFrame();
    GroundChunk chunk = SomeChunk();
    const GroundPixelBlocks blocks = { 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000 };

    const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGroundPixelRecord(frame, chunk, blocks, to); }, "pixel record");
    const uint64_t addresses[16] = { 0x7000, 0x1000, 0x2000, 0x3000, 0x7000, 0x4000, 0x7000, 0x5000, 0x6000, 0x7000, 0x7000, 0x7000, 0x7000, 0x7000, 0x7000, 0x7000 };

    for (size_t i = 0; i < 16; i++) {
        Expect(AddressAt(pixel, i * 8) == addresses[i], "pixel record: the address of a block");
    }

    for (size_t at = 128; at < 256; at++) {
        Expect(pixel[at] == std::byte{ 0 }, "pixel record: the unused words are 0");
    }

    for (size_t image = 0; image < 64; image++) {
        // Registers 4 (no baked shadow: the white mask), 5, 11, 12, 13, 16 and 17; every other one is the black picture.
        uint32_t slot = 4;
        slot = image == 4 ? 3 : image == 5 ? 6 : image == 12 ? 3 : image == 13 ? 5 : image == 16 ? 7 : image == 17 ? 40 : slot;
        Expect(WordAt(pixel, 256 + image * 4) == slot, "pixel record: the slot of a picture");
    }

    for (size_t sampler = 0; sampler < 16; sampler++) {
        Expect(WordAt(pixel, 512 + sampler * 4) == (sampler == 0 ? 8u : 9u), "pixel record: the slot of a sampler");
    }

    chunk.bakedShadow = true;
    chunk.bakedShadowSlot = 77;
    Expect(WordAt(Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGroundPixelRecord(frame, chunk, blocks, to); }, "pixel record"), 256 + 4 * 4) == 77, "pixel record: the baked shadow");

    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGroundVertexRecord(frame, { 0x8000, 0x9000, 0xA000 }, to); }, "vertex record");

    for (size_t i = 0; i < 16; i++) {
        Expect(AddressAt(vertex, i * 8) == (i == 3 ? 0x8000u : i == 4 ? 0x9000u : 0xA000u), "vertex record: the address of a block");
    }

    Expect(WordAt(vertex, 256 + 17 * 4) == 4 && WordAt(vertex, 512) == 9, "vertex record: valid slots");
}

void CheckDefaultsAndTraps() {
    // A frame and a chunk as they are made: nothing black, nothing that divides by 0, no fog.
    const GroundFrame bare;
    const GroundChunk plain;
    const float side = 100.0f / 3.0f;

    const Bytes scene = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(bare, to); }, "scene");
    Expect(RowIs(scene, 168, 1000.0f, 1.0f, 0.0f, 0.0f), "an empty list switches the fogs off");
    Expect(RowIs(scene, 0, 0.0f, 1.0e6f, 0.0f, 0.0f) && RowIs(scene, 6, 0.0f, 0.0f, 0.0f, 1.0f) && RowIs(scene, 9, 0.0f, 0.0f, 1.0f, 0.0f) && RowIs(scene, 12, 1.0f, 0.0f, 1.0f, 1.0f), "an empty list still holds one fog that draws nothing");
    Expect(RowIs(scene, 169, 1.0f, 1.0f, 0.0f, 0.0f), "a frame without a size does not divide by 0");
    Expect(RowIs(scene, 173, 0.0f, 0.0f, 1.0f, 0.0f), "up, without a view");

    const Bytes choice = Filled(GROUND_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGroundFogChoice(bare, to); }, "fog choice");
    Expect(RowIs(choice, 0, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(choice, 3, 0.0f, 0.0f, 0.0f, 1.0f), "an empty list never says that no fog is mixed");

    const Bytes light = Filled(GROUND_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundLight(bare, to); }, "light");
    Expect(RowIs(light, 0, 1.0f, 1.0f, 1.0f, 0.0f) && RowIs(light, 1, 1.0f, 1.0f, 1.0f, 0.0f) && RowIs(light, 2, 1.0f, 1.0f, 1.0f, 0.0f), "the ambient colours are white when nothing is given");
    Expect(RowsAreZero(light, 3, 9), "no sun and no highlight when nothing is given");

    const Bytes layers = Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(bare, plain, to); }, "layers");
    Expect(RowsAreZero(layers, 5, 8) && RowIs(layers, 9, 1.0f, 1.0f, 1.0f, 1.0f) && RowIs(layers, 13, -8.0f / side, -8.0f / side, 0.0f, 0.0f), "a plain chunk mixes by its weights");

    // Traps: an end of 0, a colour distance of 0, a cone of 1, equal end distances, weights that do not sum to 1.
    GroundFog trapped[6];
    trapped[0].end = 0.0f;
    trapped[0].colourDistance = 0.0f;
    trapped[0].sunCone = 1.0f;
    trapped[0].endFar = 250.0f;
    trapped[0].endNear = 250.0f;
    trapped[0].weight = 1.0f;
    trapped[1].end = -5.0f;
    trapped[1].weight = 2.0f;
    trapped[2].weight = -3.0f;
    trapped[3].weight = 5.0f;
    trapped[4].weight = 9.0f;

    GroundFrame frame;
    frame.fogs = trapped;
    const Bytes guarded = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(FloatAt(guarded, 0, 1) == 1.0e6f && FloatAt(guarded, 14, 1) == 1.0e6f, "the end of a fog is never 0 or less");
    Expect(FloatAt(guarded, 6, 3) == 1.0f, "the colour distance is never 0");
    Expect(FloatAt(guarded, 5, 0) < 1.0f && FloatAt(guarded, 5, 0) > 0.99f, "the sun cone stays under 1");
    Expect(FloatAt(guarded, 12, 0) != FloatAt(guarded, 12, 1), "the two end distances differ");
    Expect(FloatAt(guarded, 12, 3) == 0.125f && FloatAt(guarded, 26, 3) == 0.25f && FloatAt(guarded, 40, 3) == 0.0f && FloatAt(guarded, 54, 3) == 0.625f, "the weights of the mixed fogs sum to 1");
    Expect(FloatAt(guarded, 68, 3) == 9.0f, "a fog that is not mixed keeps its weight");
    Expect(FloatAt(guarded, 168, 1) == 0.0f, "a list with fogs leaves them on");

    const Bytes four = Filled(GROUND_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGroundFogChoice(frame, to); }, "fog choice");
    Expect(RowIs(four, 0, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(four, 3, 1.0f, 2.0f, 3.0f, 4.0f), "six fogs: four are mixed");

    GroundFog weightless[2];
    weightless[0].weight = 0.0f;
    weightless[1].weight = 0.0f;
    frame.fogs = weightless;
    const Bytes halves = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(FloatAt(halves, 12, 3) == 0.5f && FloatAt(halves, 26, 3) == 0.5f, "weights that are all 0 become equal ones");

    // The fog of older maps: a line from 200 to 1200, then lines that cannot be drawn. Their numbers must not divide by 0.
    GroundFog line;
    line.start = 200.0f;
    line.end = 1200.0f;
    line.nearColour = { 0.1f, 0.2f, 0.3f };
    line.farColour = line.nearColour;
    line.older = true;
    GroundFog older[4] = { line, line, line, line };
    older[1].olderPower = 2.5f;
    older[2].end = older[2].start;
    older[3].olderPower = 0.0f;
    frame.fogs = older;
    const Bytes lines = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(RowIs(lines, 1, 1.0f, 1200.0f, 0.001f, 1.0f) && RowIs(lines, 14 + 1, 1.0f, 1200.0f, 0.001f, 2.5f), "an older fog: its switch, its end, 1 / its length, its power");
    Expect(RowIs(lines, 28 + 1, 1.0f, 1.0e6f, 1.0f, 1.0f) && RowIs(lines, 42 + 1, 1.0f, 1.0e6f, 1.0f, 1.0f), "an older fog without a length or a power draws nothing");
    Expect(RowIs(lines, 3, 0.1f, 0.2f, 0.3f, 0.0f) && RowIs(lines, 4, 0.0f, 0.1f, 0.2f, 0.3f), "an older fog keeps its colours");

    // More lines that cannot be drawn, each for a reason of its own.
    constexpr float INFINITE = std::numeric_limits<float>::infinity();
    std::vector<GroundFog> broken(7, line);
    broken[0].end = 100.0f;
    broken[1].end = INFINITE;
    broken[2].end = std::numeric_limits<float>::max();
    broken[3].end = std::numeric_limits<float>::quiet_NaN();
    broken[4].start = -10.0f;
    broken[4].end = -5.0f;
    broken[5].olderPower = INFINITE;
    broken[6].olderPower = std::numeric_limits<float>::quiet_NaN();
    frame.fogs = broken;
    const Bytes none = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");

    for (uint32_t fog = 0; fog < broken.size(); ++fog) {
        Expect(RowIs(none, fog * 14 + 1, 1.0f, 1.0e6f, 1.0f, 1.0f), "an older fog that cannot be drawn draws nothing");
    }

    // An older fog beside one of now: each has its own switch.
    GroundFog both[2] = { line, GroundFog() };
    frame.fogs = both;
    const Bytes mixed = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(FloatAt(mixed, 1, 0) == 1.0f && RowIs(mixed, 14 + 1, 0.0f, 0.0f, 0.0f, 0.0f), "an older fog does not switch the next one");

    // More fogs than a frame holds: the rest is left out, nothing is written past the block.
    const std::vector<GroundFog> many(GROUND_MAX_FOGS + 5);
    frame.fogs = many;
    const Bytes full = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(FloatAt(full, 11 * 14 + 12, 3) == 1.0f && FloatAt(full, 168, 0) == 1000.0f, "twelve fogs at most");

    // A layer whose scale and offset are both 0, and layer counts out of range.
    GroundChunk chunk;
    chunk.layers = 3;
    chunk.heightOffset = { 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    chunk.heightScale = { 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    const Bytes offsets = Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(bare, chunk, to); }, "layers");
    Expect(RowIs(offsets, 9, 1.0f, 0.5f, 0.0f, 1.0f) && RowIs(offsets, 10, 1.0f, 1.0f, 1.0f, 1.0f), "the height offsets are never all 0");

    chunk.layers = 0;
    Expect(FloatAt(Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(bare, chunk, to); }, "layers"), 13, 0) != 0.0f, "a chunk has one layer at least");
    chunk.layers = 4000;
    const Bytes most = Filled(GROUND_LAYERS_BYTES, [&](std::span<std::byte> to) { return FillGroundLayers(bare, chunk, to); }, "layers");
    Expect(FloatAt(most, 20, 0) != 0.0f && RowsAreZero(most, 21, 28), "a chunk has eight layers at most");

    // The eye's height comes out of the view's matrix: a view far from the world's centre keeps it.
    GroundFrame far;
    far.groundToView = LookAlongX();
    far.groundToView.m[12] = 17000.0f;
    far.groundToView.m[13] = -52.75f;
    far.groundToView.m[14] = 16000.0f;
    GroundFog flat;
    flat.height = 50.0f;
    far.fogs = std::span<const GroundFog>(&flat, 1);
    Expect(Near(FloatAt(Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(far, to); }, "scene"), 2, 3), 2.75f), "the height of the eye over the fog's plane");
}

/// Every block and both records of a chunk, one after the other.
Bytes FillEverything(const GroundFrame& frame, const GroundChunk& chunk) {
    const size_t sizes[] = { GROUND_LAYERS_BYTES, GROUND_PLACEMENT_BYTES, GROUND_FOG_CHOICE_BYTES, GROUND_SCENE_BYTES, GROUND_EXTRA_LIGHT_BYTES, GROUND_LIGHT_BYTES,
        GROUND_VERTEX_PLACE_BYTES, GROUND_PROJECTION_BYTES, RECORD_BYTES, RECORD_BYTES };
    size_t total = 0;

    for (const size_t size : sizes) {
        total += size;
    }

    Bytes all(total);
    std::span<std::byte> rest(all);
    size_t next = 0;
    const auto take = [&]() {
        const std::span<std::byte> part = rest.first(sizes[next]);
        rest = rest.subspan(sizes[next++]);
        return part;
    };

    bool right = FillGroundLayers(frame, chunk, take());
    right = FillGroundPlacement(frame, chunk, take()) && right;
    right = FillGroundFogChoice(frame, take()) && right;
    right = FillGroundScene(frame, take()) && right;
    right = FillGroundExtraLight(frame, take()) && right;
    right = FillGroundLight(frame, take()) && right;
    right = FillGroundVertexPlace(frame, chunk.vertexColours, take()) && right;
    right = FillGroundProjection(frame, take()) && right;
    right = FillGroundPixelRecord(frame, chunk, { 1, 2, 3, 4, 5, 6, 7 }, take()) && right;
    right = FillGroundVertexRecord(frame, { 8, 9, 10 }, take()) && right;
    return right ? all : Bytes();
}

void CheckOriginMoves() {
    // The same view of the same ground, at the middle of the world and 15,000 units away and higher: the matrix
    // starts from the origin, so it is the same; the origin, the corner and the fog's plane are world places and
    // move together. Not one byte may change.
    GroundFrame frame = SomeFrame();
    GroundFog fogs[2] = { SomeFog(), SomeFog() };
    fogs[1].height = -12.0f;
    frame.fogs = fogs;
    frame.origin = { 64.0f, -128.0f, 16.0f };
    GroundChunk chunk = SomeChunk();
    chunk.corner = { 97.0f, -62.0f, 20.0f };

    const Bytes near = FillEverything(frame, chunk);
    Expect(!near.empty(), "every block is filled");

    const GroundVector3 move = { 15000.0f, -15000.0f, 256.0f };
    GroundFrame farFrame = frame;
    GroundFog farFogs[2] = { fogs[0], fogs[1] };
    farFogs[0].height += move.z;
    farFogs[1].height += move.z;
    farFrame.fogs = farFogs;
    farFrame.origin = { frame.origin.x + move.x, frame.origin.y + move.y, frame.origin.z + move.z };
    GroundChunk farChunk = chunk;
    farChunk.corner = { chunk.corner.x + move.x, chunk.corner.y + move.y, chunk.corner.z + move.z };

    Expect(near == FillEverything(farFrame, farChunk), "the same scene far from the middle of the world gives the same bytes");

    // And the check can fail: the origin moved alone changes the corner's row and the fogs' planes.
    Expect(near != FillEverything(farFrame, chunk), "an origin that moves alone changes the bytes");
}

void CheckMixedFogs() {
    // Two fogs, then four, of different weights. The numbers of the choice are whole numbers held as floats: the
    // programs turn them into integers themselves.
    GroundFrame frame = SomeFrame();
    GroundFog fogs[4];
    fogs[0].weight = 1.0f;
    fogs[1].weight = 3.0f;
    fogs[2].weight = 2.0f;
    fogs[3].weight = 2.0f;
    fogs[1].density = 0.25f;
    fogs[3].density = 0.5f;

    frame.fogs = std::span<const GroundFog>(fogs, 2);
    Bytes choice = Filled(GROUND_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGroundFogChoice(frame, to); }, "fog choice");
    Bytes scene = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(RowIs(choice, 0, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(choice, 3, 1.0f, 0.0f, 0.0f, 2.0f), "two fogs: numbers 0 and 1, a count of 2");
    Expect(WordAt(choice, 3 * ROW + 12) == 0x40000000u && WordAt(choice, 3 * ROW) == 0x3F800000u, "two fogs: the count and the number are floats");
    Expect(FloatAt(scene, 12, 3) == 0.25f && FloatAt(scene, 14 + 12, 3) == 0.75f && FloatAt(scene, 14, 2) == 0.25f, "two fogs: each record at its number, weights 1 and 3 as shares");
    Expect(RowsAreZero(scene, 28, 167) && FloatAt(scene, 168, 1) == 0.0f, "two fogs: no third record, the fogs are on");

    frame.fogs = fogs;
    choice = Filled(GROUND_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGroundFogChoice(frame, to); }, "fog choice");
    scene = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame, to); }, "scene");
    Expect(RowIs(choice, 0, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(choice, 3, 1.0f, 2.0f, 3.0f, 4.0f), "four fogs: numbers 0 to 3, a count of 4");
    Expect(WordAt(choice, 3 * ROW + 12) == 0x40800000u && WordAt(choice, 3 * ROW + 8) == 0x40400000u, "four fogs: the count and the numbers are floats");
    Expect(FloatAt(scene, 12, 3) == 0.125f && FloatAt(scene, 14 + 12, 3) == 0.375f && FloatAt(scene, 28 + 12, 3) == 0.25f && FloatAt(scene, 42 + 12, 3) == 0.25f, "four fogs: the weights as shares of their sum");
    Expect(FloatAt(scene, 42, 2) == 0.5f && RowsAreZero(scene, 56, 167), "four fogs: the fourth record at its number, no fifth");
}

void CheckThreads() {
    // Many threads fill their own memory from the same frame: every result is the one a single thread gets.
    GroundFrame frame = SomeFrame();
    const GroundFog fogs[3] = { SomeFog(), GroundFog(), SomeFog() };
    frame.fogs = fogs;
    const GroundChunk chunk = SomeChunk();
    const GroundPixelBlocks blocks = { 1, 2, 3, 4, 5, 6, 7 };

    const auto fillAll = [&](const GroundChunk& own) {
        Bytes all(GROUND_LAYERS_BYTES + GROUND_PLACEMENT_BYTES + GROUND_FOG_CHOICE_BYTES + GROUND_SCENE_BYTES + GROUND_LIGHT_BYTES + GROUND_VERTEX_PLACE_BYTES + GROUND_PROJECTION_BYTES + RECORD_BYTES);
        std::span<std::byte> rest(all);
        const auto take = [&](size_t size) {
            const std::span<std::byte> part = rest.first(size);
            rest = rest.subspan(size);
            return part;
        };

        bool right = FillGroundLayers(frame, own, take(GROUND_LAYERS_BYTES));
        right = FillGroundPlacement(frame, own, take(GROUND_PLACEMENT_BYTES)) && right;
        right = FillGroundFogChoice(frame, take(GROUND_FOG_CHOICE_BYTES)) && right;
        right = FillGroundScene(frame, take(GROUND_SCENE_BYTES)) && right;
        right = FillGroundLight(frame, take(GROUND_LIGHT_BYTES)) && right;
        right = FillGroundVertexPlace(frame, own.vertexColours, take(GROUND_VERTEX_PLACE_BYTES)) && right;
        right = FillGroundProjection(frame, take(GROUND_PROJECTION_BYTES)) && right;
        right = FillGroundPixelRecord(frame, own, blocks, take(RECORD_BYTES)) && right;
        return right ? all : Bytes();
    };

    constexpr uint32_t ROUNDS = 400;
    constexpr uint32_t KINDS = 16;
    const auto chunkOf = [&](uint32_t kind) {
        GroundChunk own = chunk;
        own.pictures = kind * 26;
        own.corner.x += static_cast<float>(kind);
        own.layers = 1 + kind % GROUND_MAX_LAYERS;
        return own;
    };

    std::vector<Bytes> expected;

    for (uint32_t kind = 0; kind < KINDS; kind++) {
        expected.push_back(fillAll(chunkOf(kind)));
    }

    const unsigned count = std::max(2u, std::thread::hardware_concurrency());
    std::vector<uint32_t> wrong(count, 0);
    std::vector<std::thread> threads;

    for (unsigned t = 0; t < count; t++) {
        threads.emplace_back([&, t] {
            for (uint32_t round = 0; round < ROUNDS; round++) {
                const uint32_t kind = (t + round) % KINDS;
                const Bytes mine = fillAll(chunkOf(kind));
                wrong[t] += mine.empty() || mine != expected[kind];
            }
        });
    }

    uint32_t total = 0;

    for (unsigned t = 0; t < count; t++) {
        threads[t].join();
        total += wrong[t];
    }

    Expect(total == 0, "fills from several threads at once");
    Expect(expected[0] != expected[1], "different chunks give different bytes");
}

/**
 * The slots, from GroundChunk::pictures on, that a translated pixel program reads. Its record is one the library
 * fills: the number of its first picture tells where the program finds it.
 */
std::set<uint32_t> PictureSlotsRead(const std::vector<uint32_t>& module) {
    // A number no other slot of the record has.
    constexpr uint32_t PICTURES = 4321;
    GroundChunk chunk;
    chunk.pictures = PICTURES;
    const Bytes record = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGroundPixelRecord(SomeFrame(), chunk, {}, to); }, "pixel record");
    uint32_t place = 0;

    while (place < RECORD_BYTES && WordAt(record, place) != PICTURES) {
        place += sizeof(uint32_t);
    }

    std::map<uint32_t, uint32_t> constants;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> offsets;
    // Of a pointer or a number: whether it is the first picture's slot, and how far from it a slot is.
    std::set<uint32_t> first;
    std::map<uint32_t, uint32_t> slot;
    std::set<uint32_t> read;
    uint32_t recordType = 0;

    for (size_t at = 5; at < module.size() && (module[at] >> 16) != 0; at += module[at] >> 16) {
        const std::span<const uint32_t> i = std::span(module).subspan(at, std::min<size_t>(module[at] >> 16, module.size() - at));
        const spv::Op op = static_cast<spv::Op>(i[0] & 0xFFFF);

        if (op == spv::Op::OpConstant && i.size() == 4) {
            constants[i[2]] = i[3];
        } else if (op == spv::Op::OpMemberDecorate && i.size() == 5 && i[3] == static_cast<uint32_t>(spv::Decoration::Offset)) {
            offsets[{ i[1], i[2] }] = i[4];
        } else if (op == spv::Op::OpTypeRuntimeArray && offsets.count({ i[2], RECORD_BLOCK_ADDRESSES })) {
            // The only array of blocks with that many members is the one of the records.
            recordType = i[2];
        } else if (op == spv::Op::OpAccessChain && i.size() == 7 && constants.count(i[6])) {
            const auto offset = offsets.find({ recordType, constants[i[6]] });

            if (offset != offsets.end() && offset->second == place) {
                first.insert(i[2]);
            }
        } else if (op == spv::Op::OpLoad && first.count(i[3])) {
            slot[i[2]] = 0;
        } else if (op == spv::Op::OpIAdd && slot.count(i[3]) && constants.count(i[4])) {
            slot[i[2]] = slot[i[3]] + constants[i[4]];
        } else if (op == spv::Op::OpAccessChain && i.size() == 5 && slot.count(i[4])) {
            read.insert(slot[i[4]]);
        }
    }

    return read;
}

/// The slots the constants of the library name for a kind of chunk, as far as its program may read them.
std::set<uint32_t> PictureSlotsNamed(const GroundKind& kind) {
    std::set<uint32_t> named;

    for (const uint32_t set : { 0u, GROUND_SECOND_SET_SLOT }) {
        if (set != 0 && kind.layers <= 4) {
            continue;
        }

        named.insert(set + GROUND_WEIGHTS_SLOT);

        for (uint32_t layer = 0; layer < 4; layer++) {
            named.insert(set + GROUND_COLOURS_SLOT + layer);

            if (kind.mix == GroundMix::Heights) {
                named.insert(set + GROUND_HEIGHTS_SLOT + layer);
            }
        }
    }

    return named;
}

} // namespace

uint32_t RunGroundFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;
    constexpr uint32_t LAYER_COUNTS[] = { 1, 4, 5, 8 };
    constexpr GroundMix MIXES[] = { GroundMix::Over, GroundMix::Weights, GroundMix::Heights };

    g_failures = 0;
    uint32_t translated = 0;

    // The programs of every kind first: they say which file to look for.
    std::vector<GroundPrograms> wanted;
    // The kind that takes a pixel program. Kinds that share one have the same number of sets and the same mix.
    std::map<uint32_t, GroundKind> kindOf;

    for (const uint32_t layers : LAYER_COUNTS) {
        for (const GroundMix mix : MIXES) {
            for (const bool shadowMask : { true, false }) {
                GroundKind kind;
                kind.layers = layers;
                kind.mix = mix;
                kind.shadowMask = shadowMask;
                GroundPrograms programs;
                Expect(ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen, "a kind of the folder check is chosen");
                wanted.push_back(programs);
                kindOf.emplace(programs.pixel.entry, kind);
            }
        }
    }

    // A folder may hold the file of a stage more than once, for several versions of the interface: all are checked.
    for (const Stage stage : { Stage::Vertex, Stage::Pixel }) {
        const std::string_view name = stage == Stage::Vertex ? wanted.front().vertex.container : wanted.front().pixel.container;
        uint32_t files = 0;
        std::error_code error;

        for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".bls" || entry.path().stem().string() != name) {
                continue;
            }

            const Bytes bytes = ReadFile(entry.path());
            Container container;

            if (!container.Open(bytes, nullptr) || container.ProgramStage() != stage) {
                continue;
            }

            files++;
            std::set<uint32_t> entries;

            for (const GroundPrograms& programs : wanted) {
                const GroundProgram& program = stage == Stage::Vertex ? programs.vertex : programs.pixel;
                Expect(program.container == name && program.stage == stage, "a chosen program names the file and the stage");
                entries.insert(program.entry);
            }

            for (const uint32_t number : entries) {
                std::vector<std::byte> program;
                Translation translation;
                std::string message;
                const bool read = container.Present(number) && container.Program(number, program, nullptr);
                Expect(read, "the folder has the entry a kind of ground takes");

                if (!read) {
                    continue;
                }

                const bool right = Translate(program, {}, translation, nullptr) && translation.stage == stage && translation.readsRecords;
                Expect(right, "a chosen program translates, for its stage, and reads its record");
                Expect(!right || !validator.Available() || validator.Validate(translation.spirv, message), "a chosen program is valid once translated");
                translated += right;

                if (right && stage == Stage::Pixel) {
                    const GroundKind& kind = kindOf.at(number);
                    const std::set<uint32_t> slots = PictureSlotsRead(translation.spirv);
                    Expect(slots == PictureSlotsNamed(kind), "a chosen program reads the slots the constants name, and no other");
                    Expect(!slots.empty() && *slots.rbegin() < (kind.layers <= 4 ? GROUND_SLOTS_UP_TO_4_LAYERS : GROUND_SLOTS_UP_TO_8_LAYERS), "a run of pictures is as long as the program reads");
                    Expect(slots.empty() || kind.mix != GroundMix::Heights || *slots.rbegin() + 1 == (kind.layers <= 4 ? GROUND_SLOTS_UP_TO_4_LAYERS : GROUND_SLOTS_UP_TO_8_LAYERS), "a run of pictures is no longer than its last slot");
                }
            }
        }

        Expect(files != 0, stage == Stage::Vertex ? "the folder has the vertex file of the ground" : "the folder has the pixel file of the ground");
    }

    printf("ground programs of the folder: %u translated\n", translated);
    return g_failures;
}

uint32_t RunGroundChecks() {
    g_failures = 0;
    CheckChoice();
    CheckSizes();
    CheckChunkBlocks();
    CheckFrameBlocks();
    CheckRecords();
    CheckDefaultsAndTraps();
    CheckOriginMoves();
    CheckMixedFogs();
    CheckThreads();
    return g_failures;
}

} // namespace ModernProgramsTest
