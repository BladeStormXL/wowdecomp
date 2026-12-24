// The checks of the programs and blocks of the buildings that need no file and no graphics device. The places of the
// numbers are written here a second time, as bytes from the start of a block, so that a row moved in the library is seen.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <spirv/unified1/spirv.hpp11>
#include <thread>
#include "engine/graphics/device/modern-programs/Building.h"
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
        printf("wrong: buildings: %s\n", what);
    }
}

void ExpectOf(bool right, const char* what, uint32_t number) {
    if (!right) {
        g_failures++;
        printf("wrong: buildings: %s (%u)\n", what, number);
    }
}

constexpr size_t ROW = 16;
constexpr size_t IMAGES_AT = 256;
constexpr size_t SAMPLERS_AT = 512;
constexpr std::byte UNTOUCHED{ 0xA5 };

/// The shaders the library draws.
constexpr uint32_t DRAWN[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 15, 16, 17, 18, 19, 20, 21, 23, 24 };
constexpr BuildingBlend BLENDS[] = { BuildingBlend::Opaque, BuildingBlend::CutOut, BuildingBlend::Blended, BuildingBlend::Added };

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

bool WordsAre(const Bytes& bytes, size_t row, uint32_t x, uint32_t y, uint32_t z, uint32_t w) {
    return WordAt(bytes, row * ROW) == x && WordAt(bytes, row * ROW + 4) == y && WordAt(bytes, row * ROW + 8) == z && WordAt(bytes, row * ROW + 12) == w;
}

bool Near(float a, float b) {
    return std::fabs(a - b) <= 2.0e-5f * std::max(1.0f, std::fabs(b));
}

bool RowIsNear(const Bytes& bytes, size_t row, float x, float y, float z, float w) {
    return Near(FloatAt(bytes, row, 0), x) && Near(FloatAt(bytes, row, 1), y) && Near(FloatAt(bytes, row, 2), z) && Near(FloatAt(bytes, row, 3), w);
}

bool RowsAreZero(const Bytes& bytes, size_t first, size_t last) {
    return std::all_of(bytes.begin() + static_cast<ptrdiff_t>(first * ROW), bytes.begin() + static_cast<ptrdiff_t>((last + 1) * ROW), [](std::byte byte) { return byte == std::byte{ 0 }; });
}

/// The rows of two blocks that differ.
std::set<size_t> RowsThatDiffer(const Bytes& a, const Bytes& b) {
    std::set<size_t> rows;

    for (size_t at = 0; at < std::min(a.size(), b.size()); at++) {
        if (a[at] != b[at]) {
            rows.insert(at / ROW);
        }
    }

    return rows;
}

BuildingFrame SomeFrame() {
    BuildingFrame building;
    Frame& frame = building.frame;
    // A view from (10, 20, 30) that looks along the world's x: right is -y, up is z, forward is x.
    frame.groundToView.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 20.0f, -30.0f, -10.0f, 1.0f };
    frame.previousGroundToView = frame.groundToView;
    frame.previousGroundToView.m[14] = -9.0f;
    frame.viewToClip.m = { 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 2.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.25f, 1.0f, 0.0f, 0.0f, -0.5f, 0.0f };
    frame.width = 800;
    frame.height = 400;
    frame.origin = { 100.0f, 200.0f, 0.0f };
    frame.light.sunDirection = { 0.0f, 0.6f, -0.8f };
    frame.light.sunColour = { 0.5f, 0.25f, 0.125f };
    frame.light.skyAmbient = { 0.1f, 0.2f, 0.3f };
    frame.light.horizonAmbient = { 0.4f, 0.5f, 0.6f };
    frame.light.groundAmbient = { 0.7f, 0.8f, 0.9f };
    frame.light.highlightStrength = 0.375f;
    frame.shadowMask = 3;
    frame.light0 = 4;
    frame.light1 = 5;
    frame.reflection = 6;
    frame.fogGrid = 7;
    frame.layerSampler = 8;
    frame.clampSampler = 9;
    building.black = 10;
    building.grey = 11;
    building.blackVolume = 12;
    building.clampUSampler = 13;
    building.clampVSampler = 14;
    building.clampBothSampler = 17;
    building.shadowMaps = 15;
    building.shadowSampler = 16;
    building.fogGridFar = 700.0f;
    building.bakedLight = 0.75f;
    return building;
}

BuildingMaterial SomeMaterial(uint32_t shader) {
    BuildingMaterial material;
    material.shader = shader;
    material.pictures = { 100, 101, 102, 103, 104, 105, 106, 107, 108 };
    material.tint = { 0.25f, 0.5f, 0.75f };
    return material;
}

BuildingLight SomeLight() {
    BuildingLight light;
    light.skyAmbient = { 0.11f, 0.12f, 0.13f };
    light.horizonAmbient = { 0.21f, 0.22f, 0.23f };
    light.groundAmbient = { 0.31f, 0.32f, 0.33f };
    light.sunColour = { 0.41f, 0.42f, 0.43f };
    return light;
}

/// A fill into memory of exactly the size, with marked bytes after it that must stay as they are.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    constexpr size_t GUARD = 32;
    Bytes bytes(size + GUARD, UNTOUCHED);
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);
    Expect(std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a fill wrote past its size");
    bytes.resize(size);
    return bytes;
}

/// Memory one byte short is refused and left as it was.
template <typename Fill>
void CheckRefused(size_t size, const Fill& fill, const char* what) {
    Bytes bytes(size - 1, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(bytes)), what);
    Expect(std::all_of(bytes.begin(), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a refused fill wrote");
    Expect(!fill(std::span<std::byte>()), what);
}

Bytes Surface(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material, const BuildingQuality& quality) {
    return Filled(BUILDING_SURFACE_BYTES, [&](std::span<std::byte> to) { return FillBuildingSurface(frame, light, material, quality, to); }, "surface");
}

Bytes LightOf(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material) {
    return Filled(BUILDING_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillBuildingLight(frame, light, material, to); }, "light");
}

Bytes PixelRecord(const BuildingFrame& frame, const BuildingMaterial& material, const BuildingQuality& quality) {
    const BuildingPixelBlocks blocks = { .surface = 1, .material = 2, .cells = 3, .scene = 4, .screen = 5, .extraLight = 6, .light = 7, .shadows = 9, .unread = 8 };
    return Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBuildingPixelRecord(frame, material, quality, blocks, to); }, "pixel record");
}

uint32_t ImageAt(const Bytes& record, uint32_t place) {
    return WordAt(record, IMAGES_AT + place * sizeof(uint32_t));
}

uint32_t SamplerAt(const Bytes& record, uint32_t place) {
    return WordAt(record, SAMPLERS_AT + place * sizeof(uint32_t));
}

uint32_t ShaderOf(const BuildingMaterial& material, const BuildingQuality& quality) {
    const Bytes block = Filled(BUILDING_MATERIAL_BYTES, [&](std::span<std::byte> to) { return FillBuildingMaterial(material, quality, to); }, "material");
    return WordAt(block, 4 * ROW);
}

uint32_t PixelEntry(const BuildingKind& kind) {
    ProgramPair programs;
    return ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen ? programs.pixel.entry : UINT32_MAX;
}

void CheckChoice() {
    ProgramPair programs;
    BuildingKind kind;

    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen, "the default is chosen");
    Expect(programs.vertex == ProgramName{ "uber", 2, Stage::Vertex } && programs.pixel == ProgramName{ "uber", 50, Stage::Pixel }, "the programs of an opaque batch");
    kind.blend = BuildingBlend::CutOut;
    Expect(PixelEntry(kind) == 50, "a cut out batch takes the program of an opaque one");
    kind.blend = BuildingBlend::Blended;
    Expect(PixelEntry(kind) == 49, "a blended batch adds up its lights itself");
    kind.blend = BuildingBlend::Added;
    Expect(PixelEntry(kind) == 49, "an added batch does too");

    // One part of the quality off at a time, for each way a batch may find its lights and its shadow.
    struct Part {
        bool BuildingQuality::*part;
        uint32_t opaque;
        uint32_t opaqueByCells;
        uint32_t opaqueByMaps;
        uint32_t blended;
        uint32_t blendedByMaps;
    };

    constexpr Part PARTS[] = {
        { &BuildingQuality::shadows, 50, 49, 49, 49, 49 },
        { &BuildingQuality::occlusion, 50, 49, 51, 49, 51 },
        { &BuildingQuality::localLights, 50, 48, 51, 48, 51 },
        { &BuildingQuality::lightCells, 50, 49, 51, 48, 48 },
        { &BuildingQuality::fullLight, 146, 145, 147, 145, 147 },
        { &BuildingQuality::fogs, 62, 61, 63, 61, 63 },
        { &BuildingQuality::fogGrid, 50, 49, 51, 49, 51 },
        { &BuildingQuality::reflections, 50, 49, 51, 49, 51 },
        { &BuildingQuality::layers, 50, 49, 51, 49, 51 },
    };

    for (const Part& part : PARTS) {
        const auto entry = [&](BuildingBlend blend, BuildingLightSource lights, bool maps) {
            BuildingKind one;
            one.blend = blend;
            one.ways = { lights, maps };
            one.quality.*part.part = false;
            return PixelEntry(one);
        };

        const uint32_t number = static_cast<uint32_t>(&part - PARTS);
        ExpectOf(entry(BuildingBlend::Opaque, BuildingLightSource::Screen, false) == part.opaque, "a part switched off, opaque", number);
        ExpectOf(entry(BuildingBlend::Opaque, BuildingLightSource::Screen, true) == part.opaque, "a part switched off, opaque: the mask goes before the maps", number);
        ExpectOf(entry(BuildingBlend::CutOut, BuildingLightSource::Cells, false) == part.opaqueByCells, "a part switched off, opaque by cells", number);
        ExpectOf(entry(BuildingBlend::Opaque, BuildingLightSource::Cells, true) == part.opaqueByMaps, "a part switched off, opaque by cells and maps", number);
        ExpectOf(entry(BuildingBlend::Blended, BuildingLightSource::Screen, false) == part.blended, "a part switched off, blended", number);
        ExpectOf(entry(BuildingBlend::Added, BuildingLightSource::Cells, true) == part.blendedByMaps, "a part switched off, blended with maps", number);
    }

    kind = {};
    kind.quality.shadows = kind.quality.occlusion = false;
    Expect(PixelEntry(kind) == 48, "neither shadows nor occlusion: no mask");
    kind.quality.fogs = kind.quality.fullLight = false;
    Expect(PixelEntry(kind) == 156, "the cheapest program");
    kind.ways = { BuildingLightSource::Cells, true };
    kind.quality.localLights = false;
    Expect(PixelEntry(kind) == 156, "the cheapest program by cells too");
    kind = {};
    kind.unfogged = true;
    Expect(PixelEntry(kind) == 62, "a material without fog");
    kind.quality.fogs = false;
    Expect(PixelEntry(kind) == 62, "a material without fog in a picture without fog");

    // Every shader number up to one past the last, and the greatest.
    for (uint32_t shader = 0; shader <= 25; shader++) {
        const bool drawn = std::ranges::find(DRAWN, shader) != std::end(DRAWN);
        const BuildingChoice refused = shader == 22 ? BuildingChoice::Parallax : shader == 25 ? BuildingChoice::Shader : BuildingChoice::Window;
        kind = {};
        kind.shader = shader;
        const BuildingChoice choice = ChooseBuildingPrograms(kind, programs);
        ExpectOf(choice == (drawn ? BuildingChoice::Chosen : refused), "the choice of a shader", shader);
        ExpectOf(drawn == (programs != ProgramPair()), "a refused shader leaves no program", shader);
        ExpectOf(drawn == (BuildingPictureCount(shader) != 0), "a drawn shader has a picture", shader);
        ExpectOf(drawn || BuildingVertexNeeds(shader) == 0, "a refused shader needs nothing", shader);
    }

    kind.shader = UINT32_MAX;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Shader, "the greatest number is refused");

    kind = {};
    kind.prepass = true;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen && programs.vertex == ProgramName{ "prepassmapobj", 4, Stage::Vertex } && programs.pixel == ProgramName{ "prepassmapobj", 0, Stage::Pixel },
        "the prepass of an opaque batch");
    kind.blend = BuildingBlend::CutOut;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen && programs.vertex == ProgramName{ "uber", 10, Stage::Vertex } && programs.pixel == ProgramName{ "uber", 52, Stage::Pixel },
        "the prepass of a cut out batch");

    for (const uint32_t shader : DRAWN) {
        const bool uncut = shader == 8 || shader == 21 || shader == 24;
        kind.shader = shader;
        ExpectOf(ChooseBuildingPrograms(kind, programs) == (uncut ? BuildingChoice::CutOutPrepass : BuildingChoice::Chosen) && (programs == ProgramPair()) == uncut, "the prepass of a cut out shader", shader);
    }

    // Its first layer alone is shader 0, which the prepass cuts.
    kind.shader = 8;
    kind.quality.layers = false;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen, "the prepass of a cut out batch without its second layer");
    kind.quality = {};
    kind.blend = BuildingBlend::Opaque;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen, "the prepass of an opaque batch of shader 8");
    kind.blend = BuildingBlend::Blended;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::BlendedPrepass && programs == ProgramPair(), "no prepass of a blended batch");
    kind.blend = BuildingBlend::Opaque;
    kind.motion = true;
    Expect(ChooseBuildingPrograms(kind, programs) == BuildingChoice::Motion && programs == ProgramPair(), "no motion");
}

void CheckSizes() {
    const BuildingFrame frame = SomeFrame();
    const BuildingMaterial material = SomeMaterial(6);
    const BuildingQuality quality;
    const BuildingPlacement placements[2] = {};

    Expect(BUILDING_SURFACE_BYTES == 28 * ROW && BUILDING_MATERIAL_BYTES == 9 * ROW && BUILDING_COORDINATES_BYTES == 2 * ROW, "the sizes of a batch's blocks");
    Expect(BUILDING_SCREEN_BYTES == 2 * ROW && BUILDING_CELLS_BYTES == 3 * ROW && BUILDING_LAMP_BYTES == 12 * ROW && BUILDING_SHADOWS_BYTES == 143 * ROW, "the sizes of the frame's blocks");
    Expect(BuildingPlacesBytes(1) == 12 * ROW && BuildingPlacesBytes(256) == 5 * ROW + 256 * 7 * ROW, "the size of the places");

    CheckRefused(BUILDING_SCENE_BYTES, [&](std::span<std::byte> to) { return FillBuildingScene(frame, to); }, "short scene");
    CheckRefused(BUILDING_EXTRA_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillBuildingExtraLight(frame, to); }, "short extra light");
    CheckRefused(BUILDING_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillBuildingLight(frame, {}, material, to); }, "short light");
    CheckRefused(BUILDING_PROJECTION_BYTES, [&](std::span<std::byte> to) { return FillBuildingProjection(frame, to); }, "short projection");
    CheckRefused(BUILDING_SCREEN_BYTES, [&](std::span<std::byte> to) { return FillBuildingScreen(frame, to); }, "short screen");
    CheckRefused(BUILDING_CELLS_BYTES, [&](std::span<std::byte> to) { return FillBuildingCells({}, true, to); }, "short cells");
    CheckRefused(BUILDING_LAMP_BYTES, [&](std::span<std::byte> to) { return FillBuildingLamp(frame, {}, to); }, "short lamp");
    CheckRefused(BUILDING_SHADOWS_BYTES, [&](std::span<std::byte> to) { return FillBuildingShadows(frame, {}, to); }, "short shadows");
    CheckRefused(BuildingPlacesBytes(2), [&](std::span<std::byte> to) { return FillBuildingPlaces(frame, placements, material, to); }, "short places");
    CheckRefused(BUILDING_SURFACE_BYTES, [&](std::span<std::byte> to) { return FillBuildingSurface(frame, {}, material, quality, to); }, "short surface");
    CheckRefused(BUILDING_MATERIAL_BYTES, [&](std::span<std::byte> to) { return FillBuildingMaterial(material, quality, to); }, "short material");
    CheckRefused(BUILDING_COORDINATES_BYTES, [&](std::span<std::byte> to) { return FillBuildingCoordinates(material, quality, to); }, "short coordinates");
    CheckRefused(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBuildingPixelRecord(frame, material, quality, {}, to); }, "short pixel record");
    CheckRefused(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBuildingVertexRecord(frame, {}, to); }, "short vertex record");

    const std::vector<BuildingPlacement> many(BUILDING_MAX_PLACEMENTS + 1);
    Bytes room(BuildingPlacesBytes(many.size()), UNTOUCHED);
    Expect(!FillBuildingPlaces(frame, {}, material, room) && !FillBuildingPlaces(frame, many, material, room) && room == Bytes(room.size(), UNTOUCHED), "no placement and too many are refused");
    Expect(FillBuildingPlaces(frame, std::span(many).first(BUILDING_MAX_PLACEMENTS), material, room), "a whole block of placements");
}

void CheckFrameBlocks() {
    BuildingFrame frame = SomeFrame();
    Fog fogs[2];
    fogs[0].density = 0.003f;
    fogs[1].weight = 3.0f;
    frame.frame.fogs = fogs;

    // The ground's blocks, but for the rows that are the buildings' own.
    const Bytes scene = Filled(BUILDING_SCENE_BYTES, [&](std::span<std::byte> to) { return FillBuildingScene(frame, to); }, "scene");
    const Bytes groundScene = Filled(GROUND_SCENE_BYTES, [&](std::span<std::byte> to) { return FillGroundScene(frame.frame, to); }, "the ground's scene");
    const auto neutralRows = [&](size_t record) {
        // Of a fog that draws nothing: its end, its plane, its thickness and its distances. The rest is 0, as an empty place.
        std::set<size_t> rows = { 168, 172 };

        for (const size_t row : { 0, 2, 6, 8, 9, 12 }) {
            rows.insert(record * 14 + row);
        }

        return rows;
    };
    Expect(RowsThatDiffer(scene, groundScene) == neutralRows(2), "the scene is the ground's but for two rows and the fog that draws nothing");
    Expect(RowIs(scene, 168, 700.0f, 0.0f, 0.0f, 0.0f) && RowIs(scene, 172, 0.0f, 0.0f, 0.75f, 0.0f), "the end of the fog grid, and the baked light");

    const Bytes light = LightOf(frame, {}, {});
    const Bytes groundLight = Filled(GROUND_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundLight(frame.frame, to); }, "the ground's light");
    Expect(RowsThatDiffer(light, groundLight) == std::set<size_t>{ 8 } && RowIs(light, 8, 0.0f, 0.375f, 0.0f, 1.0f), "the light is the ground's but for the baked light");

    Expect(Filled(BUILDING_PROJECTION_BYTES, [&](std::span<std::byte> to) { return FillBuildingProjection(frame, to); }, "projection") ==
            Filled(GROUND_PROJECTION_BYTES, [&](std::span<std::byte> to) { return FillGroundProjection(frame.frame, to); }, "the ground's projection"),
        "the projection is the ground's");
    Expect(RowsAreZero(Filled(BUILDING_EXTRA_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillBuildingExtraLight(frame, to); }, "extra light"), 0, 1), "the extra light is dark");

    const Bytes screen = Filled(BUILDING_SCREEN_BYTES, [&](std::span<std::byte> to) { return FillBuildingScreen(frame, to); }, "screen");
    Expect(RowsAreZero(screen, 0, 0) && RowIs(screen, 1, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f), "the size of the screen");

    BuildingCells cut;
    cut.nearest = 2.0f;
    cut.farthest = 500.0f;
    cut.across = 7;
    cut.down = 5;
    cut.slices = 3;
    const Bytes cells = Filled(BUILDING_CELLS_BYTES, [&](std::span<std::byte> to) { return FillBuildingCells(cut, true, to); }, "cells");
    Expect(RowIs(cells, 0, 2.0f, 0.0f, 250.0f, 0.0f) && WordsAre(cells, 1, 7, 5, 3, 0) && WordsAre(cells, 2, 1, 0, 0, 0), "the cells");
    Expect(WordsAre(Filled(BUILDING_CELLS_BYTES, [&](std::span<std::byte> to) { return FillBuildingCells(cut, false, to); }, "cells"), 2, 0, 0, 0, 0), "no light: the lists are switched off");

    // Distances that would divide by 0 or go backwards.
    for (const auto& [nearest, farthest] : { std::pair(0.0f, 500.0f), std::pair(-1.0f, 500.0f), std::pair(2.0f, 2.0f), std::pair(2.0f, 1.0f), std::pair(std::nanf(""), 500.0f), std::pair(2.0f, std::nanf("")) }) {
        cut.nearest = nearest;
        cut.farthest = farthest;
        const Bytes off = Filled(BUILDING_CELLS_BYTES, [&](std::span<std::byte> to) { return FillBuildingCells(cut, true, to); }, "cells");
        Expect(RowsAreZero(off, 0, 2), "cells without a depth switch the lists off");
    }
}

/// The fogs of the groups in the block of the scene, and what names them.
void CheckGroupFogs() {
    BuildingFrame frame = SomeFrame();
    const BuildingMaterial material = SomeMaterial(6);
    BuildingLight light = SomeLight();
    const auto sceneOf = [&] { return Filled(BUILDING_SCENE_BYTES, [&](std::span<std::byte> to) { return FillBuildingScene(frame, to); }, "scene"); };
    const auto weightOf = [](const Bytes& scene, size_t record) { return FloatAt(scene, record * 14 + 12, 3); };
    const auto densityOf = [](const Bytes& scene, size_t record) { return FloatAt(scene, record * 14, 2); };
    Fog own[2];
    own[0].density = 0.25f;
    own[0].nearColour = { 0.5f, 0.0f, 0.0f };
    own[1].density = 0.5f;
    own[1].weight = 0.75f;

    // One fog outside: the group's own comes after it and leaves its weight alone.
    Fog outside[MAX_FOGS];
    outside[0].weight = 0.5f;
    outside[0].density = 0.125f;
    frame.frame.fogs = std::span(outside).first(1);
    const Bytes without = sceneOf();
    frame.groupFogs = own;
    Bytes scene = sceneOf();
    Expect(weightOf(scene, 0) == 1.0f && densityOf(scene, 0) == 0.125f && weightOf(scene, 1) == 1.0f && densityOf(scene, 1) == 0.25f && RowIs(scene, 14 + 3, 0.5f, 0.0f, 0.0f, 0.0f) && weightOf(scene, 2) == 0.75f && densityOf(scene, 2) == 0.5f,
        "the fogs of the groups after those of the frame");
    Expect(weightOf(scene, 3) == 1.0f && densityOf(scene, 3) == 0.0f && weightOf(without, 1) == 1.0f && densityOf(without, 1) == 0.0f, "then one that draws nothing");
    Expect(BuildingGroupFog(frame, 0) == 1 && BuildingGroupFog(frame, 1) == 2 && BuildingGroupFog(frame, UINT32_MAX) == 11, "the numbers of the fogs of the groups");
    light.fogs[0] = BuildingGroupFog(frame, 1);
    light.fogCount = 1;
    Expect(RowIs(Surface(frame, light, material, {}), 0, 2.0f, 0.0f, 2.0f, 0.0f), "a group takes one, and its colours");

    // No fog outside: the ground has none, the group has its own.
    frame.frame.fogs = {};
    scene = sceneOf();
    Expect(BuildingGroupFog(frame, 0) == 1 && densityOf(scene, 0) == 0.0f && weightOf(scene, 0) == 1.0f && densityOf(scene, 1) == 0.25f && FloatAt(scene, 168, 1) == 0.0f, "a fog of a group in a frame without fogs");
    frame.groupFogs = {};
    Expect(FloatAt(sceneOf(), 168, 1) == 1.0f, "no fog at all: the switch");

    // A full list: what does not fit is left out, and there is no place for the fog that draws nothing.
    frame.frame.fogs = std::span(outside).first(MAX_FOGS - 1);
    frame.groupFogs = own;
    scene = sceneOf();
    Expect(densityOf(scene, 11) == 0.25f, "the last place of the list");
    light.fogs[0] = 11;
    light.fogShare = 0.0f;
    Expect(FloatAt(Surface(frame, light, material, {}), 0, 0) == 11.0f && FloatAt(Surface(frame, light, material, {}), 25, 2) == 0.0f, "no place left for a share of 0");
    frame.groupFogs = {};
    Expect(FloatAt(Surface(frame, light, material, {}), 0, 0) == 11.0f && weightOf(sceneOf(), 11) == 1.0f && densityOf(sceneOf(), 11) == 0.0f, "a share of 0 takes the fog that draws nothing");
}

void CheckGlow() {
    const BuildingFrame frame = SomeFrame();
    BuildingLight light = SomeLight();
    BuildingMaterial material = SomeMaterial(6);
    const Bytes plain = LightOf(frame, {}, {});
    const Bytes plainSurface = Surface(frame, light, material, {});

    Expect(!BuildingLightIsOwn(light, material) && LightOf(frame, light, material) == plain, "a plain batch takes the light block of the frame");
    material.glow = { 0.5f, 0.25f, 0.125f };
    light.highlight = { 0.0f, 0.25f, 0.5f };
    Expect(BuildingLightIsOwn(light, material) && BuildingLightIsOwn({}, material) && BuildingLightIsOwn(light, {}), "a glow and a highlight need a light block of their own");

    // The sum (0.5, 0.5, 0.625) goes on the three ambient colours, outside and in the rooms, and on nothing else.
    const Bytes glowing = LightOf(frame, light, material);
    Expect(RowsThatDiffer(glowing, plain) == std::set<size_t>{ 0, 1, 2 }, "a glow changes the ambient colours of outside alone");
    Expect(RowIsNear(glowing, 0, 0.6f, 0.7f, 0.925f, 0.0f) && RowIsNear(glowing, 1, 0.9f, 1.0f, 1.225f, 0.0f) && RowIsNear(glowing, 2, 1.2f, 1.3f, 1.525f, 0.0f), "a glow outside");
    const Bytes glowingSurface = Surface(frame, light, material, {});
    Expect(RowsThatDiffer(glowingSurface, plainSurface) == std::set<size_t>{ 20, 21, 22 }, "a glow changes the ambient colours of a room alone");
    Expect(RowIsNear(glowingSurface, 20, 0.61f, 0.62f, 0.755f, 0.0f) && RowIsNear(glowingSurface, 21, 0.81f, 0.82f, 0.955f, 0.0f) && RowIsNear(glowingSurface, 22, 0.71f, 0.72f, 0.855f, 0.0f), "a glow in a room");
    material.unlit = true;
    Expect(!BuildingLightIsOwn(light, material) && LightOf(frame, light, material) == plain, "an unlit material has no glow");

    light = SomeLight();
    light.ownOutside = true;
    light.outsideAmbient = { 0.9f, 0.8f, 0.7f };
    light.outsideSunColour = { 0.6f, 0.5f, 0.4f };
    material = SomeMaterial(6);
    Expect(BuildingLightIsOwn(light, material), "a light of outside of its own needs a light block");
    const Bytes window = LightOf(frame, light, material);
    Expect(RowsThatDiffer(window, plain) == std::set<size_t>{ 0, 1, 2, 6 } && RowIs(window, 0, 0.9f, 0.8f, 0.7f, 0.0f) && RowIs(window, 1, 0.9f, 0.8f, 0.7f, 0.0f) && RowIs(window, 2, 0.9f, 0.8f, 0.7f, 0.0f) && RowIs(window, 6, 0.6f, 0.5f, 0.4f, 0.0f),
        "the light of outside of a window");
    Expect(Surface(frame, light, material, {}) == plainSurface, "which leaves the rooms as they are");
}

void CheckLamps() {
    const BuildingFrame frame = SomeFrame();
    const auto recordOf = [&](const BuildingLamp& lamp) { return Filled(BUILDING_LAMP_BYTES, [&](std::span<std::byte> to) { return FillBuildingLamp(frame, lamp, to); }, "lamp"); };
    BuildingLamp lamp;
    lamp.place = { 15.0f, 18.0f, 33.0f };
    lamp.colour = { 1.0f, 2.0f, 3.0f };
    lamp.start = 3.0f;
    lamp.end = 7.0f;
    Bytes record = recordOf(lamp);
    Expect(RowsAreZero(record, 0, 3) && RowIs(record, 4, 2.0f, 3.0f, 5.0f, 0.0f), "the lamp in view space");
    Expect(RowIs(record, 6, 1.0f, 2.0f, 3.0f, 7.0f) && RowIs(record, 7, 1.0f, 2.0f, 3.0f, 3.0f) && RowIs(record, 8, 3.0f, 0.0f, 0.25f, 1.0f) && RowsAreZero(record, 9, 11), "the colour of the lamp and its fall");

    // Along the world's x, so forward; 60 degrees where it ends.
    lamp.cone = true;
    lamp.direction = { 1.0f, 0.0f, 0.0f };
    lamp.innerAngle = 0.0f;
    lamp.outerAngle = 1.04719755f;
    lamp.edgePower = 2.5f;
    record = recordOf(lamp);
    Expect(RowIs(record, 5, 0.0f, 0.0f, 1.0f, 0.0f) && RowIs(record, 8, 3.0f, 0.0f, 0.25f, 2.5f) && RowIsNear(record, 10, 1.0f, 0.5f, 2.0f, 0.0f) && WordsAre(record, 11, 1, 0, 0, 0), "a cone");
    lamp.innerAngle = lamp.outerAngle;
    lamp.end = lamp.start;
    record = recordOf(lamp);
    Expect(std::isfinite(FloatAt(record, 8, 2)) && FloatAt(record, 6, 3) > FloatAt(record, 7, 3) && std::isfinite(FloatAt(record, 10, 2)) && FloatAt(record, 10, 0) > FloatAt(record, 10, 1),
        "a lamp and a cone that end where they start divide by no 0");
    lamp.innerAngle = 1.0f;
    lamp.outerAngle = 3.0f;
    record = recordOf(lamp);
    Expect(FloatAt(record, 10, 1) == 0.0f && Near(FloatAt(record, 10, 2), 1.0f / std::cos(1.0f)), "a cone past a quarter of a turn stops there");
}

void CheckShadows() {
    const BuildingFrame frame = SomeFrame();
    const auto blockOf = [&](const BuildingShadows& shadows) { return Filled(BUILDING_SHADOWS_BYTES, [&](std::span<std::byte> to) { return FillBuildingShadows(frame, shadows, to); }, "shadows"); };
    BuildingShadows shadows;
    Bytes block = blockOf(shadows);
    Expect(WordsAre(block, 46, 1, 0, 0, 0) && FloatAt(block, 142, 0) == 1.0f && WordAt(block, 142 * ROW + 4) == 0 && WordAt(block, 142 * ROW + 8) == 0, "no map: the sun is not kept out");

    shadows.count = 2;
    shadows.size = 512.0f;
    shadows.maps[0].farthest = 18.0f;
    shadows.maps[1].farthest = 55.0f;
    // Across the map: y / 4 + 1; down: z / 8; the depth: x / 100.
    shadows.maps[1].toMap.m = { 0.0f, 0.0f, 0.01f, 0.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.125f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f };
    block = blockOf(shadows);
    Expect(WordsAre(block, 46, 2, 0, 0, 0) && WordAt(block, 142 * ROW + 4) == 1 && FloatAt(block, 5, 0) == 18.0f && RowIs(block, 11, 55.0f, 512.0f, 0.0f, 0.0f) && RowIs(block, 10, 0.0f, 0.0f, 1.0f, 1.0f), "two maps");
    // A place in view space (right 2, up 3, forward 5) is the ground's (15, 18, 33): across 5.5, down 4.125, depth 0.15.
    const auto onMap = [&](size_t row) { return 2.0f * FloatAt(block, row, 0) + 3.0f * FloatAt(block, row, 1) + 5.0f * FloatAt(block, row, 2) + FloatAt(block, row, 3); };
    Expect(Near(onMap(6), 5.5f) && Near(onMap(7), 4.125f) && Near(onMap(8), 0.15f) && RowIs(block, 9, 0.0f, 0.0f, 0.0f, 1.0f), "from view space to the second map");
    Expect(RowIs(block, 30, -1.0f / 512.0f, -1.0f / 512.0f, 1.0f / 512.0f, -1.0f / 512.0f) && RowIs(block, 31, -1.0f / 512.0f, 1.0f / 512.0f, 1.0f / 512.0f, 1.0f / 512.0f), "the points read around a place");
    shadows.count = 9;
    Expect(WordAt(blockOf(shadows), 46 * ROW) == 4, "four maps at most");
}

void CheckPlaces() {
    const BuildingFrame frame = SomeFrame();
    BuildingMaterial material = SomeMaterial(6);
    material.shift = { Vector2{ 0.5f, 0.25f }, Vector2{ 0.125f, 0.75f } };

    // Turned a quarter around the height, made twice as large, moved to (15, 18, 33).
    BuildingPlacement placements[2];
    placements[1].toGround.m = { 0.0f, 2.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 15.0f, 18.0f, 33.0f, 1.0f };
    placements[1].previousToGround = placements[1].toGround;
    placements[1].bakedOutside = 0.625f;
    const Bytes places = Filled(BuildingPlacesBytes(2), [&](std::span<std::byte> to) { return FillBuildingPlaces(frame, placements, material, to); }, "places");

    Expect(RowIs(places, 0, 1.0f, 0.0f, 0.0f, 0.5f) && RowIs(places, 1, 0.0f, 1.0f, 0.0f, 0.25f) && RowIs(places, 2, 1.0f, 0.0f, 0.0f, 0.125f) && RowIs(places, 3, 0.0f, 1.0f, 0.0f, 0.75f), "the coordinates move");
    Expect(RowsAreZero(places, 4, 4), "no clip plane");
    Expect(RowIs(places, 5, 0.0f, -1.0f, 0.0f, 20.0f) && RowIs(places, 6, 0.0f, 0.0f, 1.0f, -30.0f) && RowIs(places, 7, 1.0f, 0.0f, 0.0f, -10.0f), "a building at the origin goes through the view alone");
    Expect(RowIs(places, 8, 0.0f, -1.0f, 0.0f, 20.0f) && RowIs(places, 10, 1.0f, 0.0f, 0.0f, -9.0f) && RowIs(places, 11, 0.0f, 1.0f, 0.0f, 0.0f), "the frame before, and no fade");
    // The place of the file (1, 0, 0) is the ground's (15, 20, 33): right 0, up 3, forward 5.
    Expect(RowIs(places, 12, -2.0f, 0.0f, 0.0f, 2.0f) && RowIs(places, 13, 0.0f, 0.0f, 2.0f, 3.0f) && RowIs(places, 14, 0.0f, -2.0f, 0.0f, 5.0f), "a building that is turned, moved and made larger");
    Expect(RowIs(places, 17, 0.0f, -2.0f, 0.0f, 6.0f) && RowIs(places, 18, 0.0f, 1.0f, 0.625f, 0.0f), "the second building of the frame before, and its baked light outside");

    // The second layer of shader 8 on the world: rows 2 and 3 bring a place in view space back to the world's x and y,
    // up to whole repeats of a layer, 1 / 0.24 units long.
    material.shader = 8;
    const Bytes terrain = Filled(BuildingPlacesBytes(1), [&](std::span<std::byte> to) { return FillBuildingPlaces(frame, std::span(placements).first(1), material, to); }, "places");
    // In view space, the world's (103, 207, 5): right 13, up -25, forward -7.
    const auto onWorld = [&](size_t row) { return 13.0f * FloatAt(terrain, row, 0) - 25.0f * FloatAt(terrain, row, 1) - 7.0f * FloatAt(terrain, row, 2) + FloatAt(terrain, row, 3); };
    const auto repeats = [](float a, float b) { return std::fabs(std::remainder((a - b) * 0.24f, 1.0f)) < 1.0e-4f; };
    Expect(repeats(onWorld(2), 103.0f) && repeats(onWorld(3), 207.0f), "a layer on the world lies as the ground's");
    Expect(!repeats(onWorld(2), 104.0f), "and the check can fail");
    Expect(RowIs(terrain, 0, 1.0f, 0.0f, 0.0f, 0.5f), "its first layer moves as any other");
}

void CheckSurface() {
    BuildingFrame frame = SomeFrame();
    BuildingLight light = SomeLight();
    BuildingMaterial material = SomeMaterial(6);
    BuildingQuality quality;

    const Bytes plain = Surface(frame, light, material, quality);
    Expect(RowsAreZero(plain, 0, 2) && RowIs(plain, 3, 0.0f, 0.0f, 0.0f, 1.0f) && RowsAreZero(plain, 4, 4), "a frame without fogs still counts one");
    Expect(RowIs(plain, 5, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(plain, 6, 1.0f, 0.0f, 0.0f, 0.0f) && RowsAreZero(plain, 7, 17) && RowIs(plain, 18, 1.0f, 1.0f, 0.0f, 0.0f) && RowsAreZero(plain, 19, 19), "nothing fades or tints");
    Expect(RowIs(plain, 20, 0.11f, 0.12f, 0.13f, 0.0f) && RowIs(plain, 21, 0.31f, 0.32f, 0.33f, 0.0f) && RowIs(plain, 22, 0.21f, 0.22f, 0.23f, 0.0f) && RowIs(plain, 23, 0.41f, 0.42f, 0.43f, 0.0f),
        "the light of the rooms: sky, ground, horizon, sun");
    Expect(RowsAreZero(plain, 24, 24) && RowIs(plain, 25, 1.0f, 1.0f, 1.0f, 0.0f) && WordsAre(plain, 26, 1, 2, 0, 1) && RowsAreZero(plain, 27, 27), "all of the fog, lit, opaque");

    // The alpha, and the fog grid that only blended batches read.
    constexpr uint32_t ALPHAS[] = { 1, 2, 0, 4 };

    for (uint32_t i = 0; i < 4; i++) {
        material.blend = BLENDS[i];
        const Bytes surface = Surface(frame, light, material, quality);
        ExpectOf(WordAt(surface, 26 * ROW) == ALPHAS[i] && FloatAt(surface, 1, 3) == (i >= 2 ? 1.0f : 0.0f) && RowIs(surface, 2, i == 3 ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f), "the alpha, the fog grid and the fog of a blend", i);
    }

    quality.fogGrid = false;
    Expect(FloatAt(Surface(frame, light, material, quality), 1, 3) == 0.0f, "the fog grid is switched off");
    quality = {};
    material.unfogged = true;
    Expect(FloatAt(Surface(frame, light, material, quality), 1, 3) == 0.0f && FloatAt(Surface(frame, light, material, quality), 25, 2) == 0.0f, "a material without fog takes none");
    material = SomeMaterial(6);
    material.unlit = true;
    Expect(WordsAre(Surface(frame, light, material, quality), 26, 1, 0, 0, 1), "a material without light");
    material.unlit = false;
    quality.fogs = false;
    Expect(FloatAt(Surface(frame, light, material, quality), 25, 2) == 0.0f, "a picture without fog");
    quality = {};
    light.fogShare = 0.25f;
    Expect(FloatAt(Surface(frame, light, material, quality), 25, 2) == 0.25f, "a share of the fog");

    // The fogs of the frame, then some of the group's own.
    const Fog fogs[6] = {};
    frame.frame.fogs = std::span(fogs).first(2);
    Expect(RowIs(Surface(frame, light, material, quality), 3, 1.0f, 0.0f, 0.0f, 2.0f), "the two fogs of a frame");
    frame.frame.fogs = fogs;
    Expect(RowIs(Surface(frame, light, material, quality), 3, 1.0f, 2.0f, 3.0f, 4.0f), "four fogs at most");
    light.fogs = { 5, 4, 0, 0 };
    light.fogCount = 1;
    Expect(RowIs(Surface(frame, light, material, quality), 0, 5.0f, 0.0f, 5.0f, 0.0f) && RowIs(Surface(frame, light, material, quality), 3, 0.0f, 0.0f, 0.0f, 1.0f), "a fog of the group's own");
    light.fogCount = 2;
    Expect(RowIs(Surface(frame, light, material, quality), 3, 4.0f, 0.0f, 0.0f, 2.0f), "two of them");
    light.fogs[0] = 999;
    Expect(FloatAt(Surface(frame, light, material, quality), 0, 0) == 5.0f, "a number past the last fog is taken as the last");
    light.fogs[1] = 7;
    Expect(FloatAt(Surface(frame, light, material, quality), 3, 0) == 5.0f, "in the other places too");

    // No fog at all, by the share, the material or the quality: the one after the last, which draws nothing.
    light.fogShare = 0.0f;
    const Bytes bare = Surface(frame, light, material, quality);
    Expect(RowIs(bare, 0, 6.0f, 0.0f, 6.0f, 0.0f) && RowIs(bare, 3, 0.0f, 0.0f, 0.0f, 1.0f) && FloatAt(bare, 25, 2) == 0.0f, "a share of 0");
    light.fogShare = 1.0f;
    material.unfogged = true;
    Expect(FloatAt(Surface(frame, light, material, quality), 0, 0) == 6.0f, "a material without fog names it too");
}

/// What a shader of a file becomes, its sets of coordinates and the slots of its pictures by register.
struct Expected {
    uint32_t shader;
    uint32_t drawn;
    std::array<uint32_t, 3> sources;
    std::map<uint32_t, uint32_t> images;
};

void CheckShader(const Expected& expected, const BuildingQuality& quality, const char* what) {
    const BuildingFrame frame = SomeFrame();
    const BuildingMaterial material = SomeMaterial(expected.shader);
    const Bytes coordinates = Filled(BUILDING_COORDINATES_BYTES, [&](std::span<std::byte> to) { return FillBuildingCoordinates(material, quality, to); }, "coordinates");
    const Bytes record = PixelRecord(frame, material, quality);

    ExpectOf(ShaderOf(material, quality) == expected.drawn && WordsAre(coordinates, 0, expected.drawn, 0, 0, 0), what, expected.shader);
    ExpectOf(WordsAre(coordinates, 1, expected.sources[0], expected.sources[1], expected.sources[2], 0), what, expected.shader);

    for (const uint32_t place : { 0u, 1u, 2u, 3u, 4u, 17u, 18u, 19u, 20u }) {
        const auto found = expected.images.find(place);
        ExpectOf(ImageAt(record, place) == (found == expected.images.end() ? 10u : found->second), what, expected.shader);
    }
}

void CheckShaders() {
    constexpr uint32_t BLACK = 10;
    constexpr uint32_t GREY = 11;
    const Expected full[] = {
        { 0, 0, { 0, 4, 4 }, { { 0, 100 } } },
        { 1, 1, { 0, 4, 4 }, { { 0, 100 } } },
        { 2, 2, { 0, 4, 4 }, { { 0, 100 } } },
        { 3, 3, { 0, 3, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 4, 4, { 0, 4, 4 }, { { 0, 100 } } },
        { 5, 5, { 0, 3, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 6, 6, { 0, 1, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 7, 7, { 0, 1, 2 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 8, 8, { 0, 5, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 9, 9, { 0, 1, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 11, 11, { 0, 2, 1 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 12, 12, { 0, 2, 1 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 13, 13, { 0, 1, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 15, 15, { 0, 1, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 16, 16, { 0, 4, 4 }, { { 0, 100 } } },
        { 17, 17, { 0, 2, 1 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 18, 18, { 0, 1, 6 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 19, 19, { 0, 1, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 20, 20, { 0, 1, 6 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 21, 21, { 0, 4, 4 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
        { 23, 23, { 0, 4, 4 }, { { 0, 100 }, { 1, 101 }, { 2, 102 }, { 3, 103 }, { 4, 104 }, { 17, 105 }, { 18, 106 }, { 19, 107 }, { 20, 108 } } },
        { 24, 24, { 0, 3, 4 }, { { 0, 100 }, { 1, 101 }, { 2, 102 } } },
    };
    static_assert(std::size(full) == std::size(DRAWN));

    for (const Expected& expected : full) {
        CheckShader(expected, {}, "a shader with all of the quality");
        ExpectOf(BuildingPictureCount(expected.shader) == expected.images.size(), "the count of pictures", expected.shader);

        // The sets it reads are those it says it needs.
        const auto reads = [&](uint32_t source) { return std::ranges::find(expected.sources, source) != expected.sources.end(); };
        const uint32_t needs = BuildingVertexNeeds(expected.shader);
        ExpectOf(expected.shader == 23 ? needs == (BUILDING_COORDINATES_2 | BUILDING_COORDINATES_3 | BUILDING_COORDINATES_4 | BUILDING_WEIGHTS)
                                       : ((needs & BUILDING_COORDINATES_2) != 0) == reads(1) && ((needs & BUILDING_COORDINATES_3) != 0) == reads(6),
            "the sets of coordinates a shader needs", expected.shader);
    }

    BuildingQuality quality;
    quality.reflections = false;
    const Expected noMirror[] = {
        { 3, 4, { 0, 4, 4 }, { { 0, 100 } } },
        { 5, 4, { 0, 4, 4 }, { { 0, 100 } } },
        { 7, 13, { 0, 1, 4 }, { { 0, 100 }, { 1, 101 } } },
        { 11, 11, { 0, 2, 1 }, { { 0, 100 }, { 1, GREY }, { 2, 102 } } },
        { 12, 12, { 0, 2, 1 }, { { 0, 100 }, { 1, BLACK }, { 2, 102 } } },
        { 17, 17, { 0, 2, 1 }, { { 0, 100 }, { 1, GREY }, { 2, 102 } } },
        { 23, 23, { 0, 4, 4 }, { { 0, BLACK }, { 1, 101 }, { 2, 102 }, { 3, 103 }, { 4, 104 }, { 17, 105 }, { 18, 106 }, { 19, 107 }, { 20, 108 } } },
        { 24, 24, { 0, 3, 4 }, { { 0, 100 }, { 1, BLACK }, { 2, 102 } } },
    };

    for (const Expected& expected : full) {
        const auto found = std::ranges::find(noMirror, expected.shader, &Expected::shader);
        CheckShader(found == std::end(noMirror) ? expected : *found, quality, "a shader without reflections");
    }

    // The first layer alone: with its alpha for the shaders that cut out by it. What has one layer keeps its shader.
    quality = {};
    quality.layers = false;
    const std::set<uint32_t> toDiffuse = { 6, 8, 9, 15, 18, 19, 20 };
    const std::set<uint32_t> toOpaque = { 7, 11, 12, 13, 17 };

    for (Expected expected : full) {
        if (toDiffuse.count(expected.shader) || toOpaque.count(expected.shader)) {
            expected = { expected.shader, toDiffuse.count(expected.shader) ? 0u : 4u, { 0, 4, 4 }, { { 0, 100 } } };
        } else if (expected.shader == 23) {
            expected = { 23, 4, { 0, 4, 4 }, { { 0, 101 } } };
        } else if (expected.shader == 21) {
            expected.images[2] = BLACK;
        }

        CheckShader(expected, quality, "a shader without its other layers");
    }

    quality.reflections = false;
    CheckShader({ 5, 4, { 0, 4, 4 }, { { 0, 100 } } }, quality, "neither layers nor reflections");

    const Bytes tinted = Filled(BUILDING_MATERIAL_BYTES, [&](std::span<std::byte> to) { return FillBuildingMaterial(SomeMaterial(23), {}, to); }, "material");
    Expect(RowsAreZero(tinted, 0, 3) && WordsAre(tinted, 4, 23, 0, 0, 0) && RowIs(tinted, 5, 0.25f, 0.5f, 0.75f, 0.0f) && RowsAreZero(tinted, 6, 8), "the tint of a material");
}

void CheckRecords() {
    const BuildingFrame frame = SomeFrame();
    BuildingMaterial material = SomeMaterial(6);
    BuildingQuality quality;
    Bytes record = PixelRecord(frame, material, quality);

    // Surface at 0, material at 2, cells at 4, scene at 5, screen at 6, extra light at 7, light at 8, shadows at 9; the others unread.
    constexpr uint64_t PIXEL[16] = { 1, 8, 2, 8, 3, 4, 5, 6, 7, 9, 8, 8, 8, 8, 8, 8 };

    for (uint32_t i = 0; i < 16; i++) {
        ExpectOf(AddressAt(record, i * sizeof(uint64_t)) == PIXEL[i], "the address of a pixel block", i);
    }

    Expect(ImageAt(record, 11) == 4 && ImageAt(record, 12) == 3 && ImageAt(record, 13) == 10 && ImageAt(record, 16) == 7 && ImageAt(record, 23) == 5 && ImageAt(record, 24) == 12, "the pictures of the passes");
    Expect(ImageAt(record, 6) == 15 && SamplerAt(record, 6) == 16, "the maps of the sun and what compares them");
    Expect(ImageAt(record, 5) == 10 && ImageAt(record, 63) == 10, "a register that is not read has the black picture");
    Expect(SamplerAt(record, 0) == 8 && SamplerAt(record, 4) == 8 && SamplerAt(record, 5) == 9 && SamplerAt(record, 11) == 9 && SamplerAt(record, 15) == 9, "a material that repeats, and the clamped rest");

    for (uint32_t clamp = 0; clamp < 4; clamp++) {
        constexpr uint32_t SAMPLERS[] = { 8, 13, 14, 17 };
        material.clampU = clamp & 1;
        material.clampV = clamp & 2;
        ExpectOf(SamplerAt(PixelRecord(frame, material, quality), 3) == SAMPLERS[clamp], "the sampler of a material", clamp);
    }

    quality.localLights = false;
    record = PixelRecord(frame, material, quality);
    Expect(ImageAt(record, 11) == 10 && ImageAt(record, 23) == 10, "no local lights: the black picture");
    quality = {};
    material.blend = BuildingBlend::Blended;
    record = PixelRecord(frame, material, quality);
    Expect(ImageAt(record, 11) == 10 && ImageAt(record, 23) == 10 && ImageAt(record, 24) == 12, "a blended batch never takes the lights of the screen");

    // A texture that is missing.
    material = SomeMaterial(12);
    material.pictures.fill(BUILDING_NO_PICTURE);
    record = PixelRecord(frame, material, quality);
    Expect(ImageAt(record, 0) == 11 && ImageAt(record, 1) == 10 && ImageAt(record, 2) == 10, "a missing layer is grey, a missing mirror or glow black");
    material.shader = 21;
    record = PixelRecord(frame, material, quality);
    Expect(ImageAt(record, 0) == 11 && ImageAt(record, 1) == 10 && ImageAt(record, 2) == 10, "a missing baked light is black");
    Expect(BuildingMaterial().pictures[8] == BUILDING_NO_PICTURE, "a texture that is not given is missing");

    record = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBuildingVertexRecord(frame, { 1, 2, 3, 4 }, to); }, "vertex record");
    Expect(AddressAt(record, 0) == 4 && AddressAt(record, 8) == 1 && AddressAt(record, 16) == 2 && AddressAt(record, 24) == 4 && AddressAt(record, 32) == 3 && AddressAt(record, 40) == 4, "the addresses of the vertex blocks");
}

/// What a translated program reads, in one row of numbers: blocks from 0, pictures from 100, samplers from 200, the
/// locations of the vertices from 300; and what it asks of a device.
struct Reads {
    std::set<uint32_t> places;
    std::set<uint32_t> capabilities;
    /// The bindings of the lists of the lights, where it has them.
    std::set<uint32_t> bindings;
};

Reads ReadsOf(const std::vector<uint32_t>& module, Stage stage) {
    std::map<uint32_t, uint32_t> constants;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> offsets;
    std::map<uint32_t, uint32_t> locations;
    uint32_t recordType = 0;
    Reads reads;

    for (size_t at = 5; at < module.size() && (module[at] >> 16) != 0; at += module[at] >> 16) {
        const std::span<const uint32_t> i = std::span(module).subspan(at, std::min<size_t>(module[at] >> 16, module.size() - at));
        const spv::Op op = static_cast<spv::Op>(i[0] & 0xFFFF);

        if (op == spv::Op::OpCapability) {
            reads.capabilities.insert(i[1]);
        } else if (op == spv::Op::OpConstant && i.size() == 4) {
            constants[i[2]] = i[3];
        } else if (op == spv::Op::OpMemberDecorate && i.size() == 5 && i[3] == static_cast<uint32_t>(spv::Decoration::Offset)) {
            offsets[{ i[1], i[2] }] = i[4];
        } else if (op == spv::Op::OpDecorate && i.size() == 4 && i[2] == static_cast<uint32_t>(spv::Decoration::Location)) {
            locations[i[1]] = i[3];
        } else if (op == spv::Op::OpDecorate && i.size() == 4 && i[2] == static_cast<uint32_t>(spv::Decoration::Binding)) {
            reads.bindings.insert(i[3]);
        } else if (op == spv::Op::OpTypeRuntimeArray && offsets.count({ i[2], RECORD_BLOCK_ADDRESSES })) {
            // The only array of blocks with that many members is the one of the records.
            recordType = i[2];
        } else if (op == spv::Op::OpVariable && stage == Stage::Vertex && i[3] == static_cast<uint32_t>(spv::StorageClass::Input) && locations.count(i[2])) {
            reads.places.insert(300 + locations[i[2]]);
        } else if (op == spv::Op::OpAccessChain && i.size() == 7 && constants.count(i[6])) {
            const auto offset = offsets.find({ recordType, constants[i[6]] });

            if (offset != offsets.end()) {
                const uint32_t place = offset->second;
                reads.places.insert(place < IMAGES_AT ? place / 8 : place < SAMPLERS_AT ? 100 + (place - IMAGES_AT) / 4 : 200 + (place - SAMPLERS_AT) / 4);
            }
        }
    }

    return reads;
}

/// The registers the library gives a value of their own, in the numbers of Reads.
bool IsGiven(uint32_t number, const ProgramName& program) {
    if (program.stage == Stage::Vertex) {
        return number == 1 || number == 2 || number == 4 || number >= 300;
    }

    // Those of the maps that stay, 7 and 8, and of the normals of the prepass, 13, are named by the programs and never read:
    // the blocks switch off what does.
    static const std::set<uint32_t> ALWAYS = { 0, 2, 5, 6, 7, 8, 100, 101, 102, 103, 104, 111, 112, 113, 116, 117, 118, 119, 120, 123, 200, 201, 202, 203, 204, 211, 212, 213 };
    static const std::set<uint32_t> CELLS = { 4, 124 };
    static const std::set<uint32_t> MAPS = { 9, 106, 107, 108, 206 };
    const bool cells = program.container == "uber" && program.entry % 2 == 1;
    return ALWAYS.count(number) || (cells && CELLS.count(number)) || (cells && program.entry % 4 == 3 && MAPS.count(number));
}

/// Every program the choice can give.
std::set<std::tuple<std::string_view, uint32_t, Stage>> AllPrograms() {
    std::set<std::tuple<std::string_view, uint32_t, Stage>> programs;

    for (const BuildingBlend blend : BLENDS) {
        for (uint32_t parts = 0; parts < 1024; parts++) {
            BuildingKind kind;
            kind.blend = blend;
            kind.quality.shadows = !(parts & 1);
            kind.quality.occlusion = !(parts & 2);
            kind.quality.localLights = !(parts & 4);
            kind.quality.lightCells = !(parts & 8);
            kind.quality.fullLight = !(parts & 16);
            kind.quality.fogs = !(parts & 32);
            kind.unfogged = parts & 64;
            kind.prepass = parts & 128;
            kind.ways.lights = parts & 256 ? BuildingLightSource::Cells : BuildingLightSource::Screen;
            kind.ways.shadowMaps = parts & 512;
            ProgramPair pair;

            if (ChooseBuildingPrograms(kind, pair) == BuildingChoice::Chosen) {
                programs.insert({ pair.vertex.container, pair.vertex.entry, Stage::Vertex });
                programs.insert({ pair.pixel.container, pair.pixel.entry, Stage::Pixel });
            }
        }
    }

    return programs;
}

/// One program of a file of the folder, translated: it is what the choice takes it for, and the library fills what it reads.
void CheckProgram(const ProgramName& program, const Container& container, const Validator& validator, std::set<uint32_t>& capabilities, std::set<uint32_t>& bindings) {
    std::vector<std::byte> inside;
    Translation translation;
    std::string message;

    if (!container.Present(program.entry) || !container.Program(program.entry, inside, nullptr)) {
        ExpectOf(false, "the folder has the entry a batch takes", program.entry);
        return;
    }

    if (!Translate(inside, {}, translation, nullptr) || translation.stage != program.stage) {
        ExpectOf(false, "a chosen program translates, for its stage", program.entry);
        return;
    }

    ExpectOf(!validator.Available() || validator.Validate(translation.spirv, message), "a chosen program is valid once translated", program.entry);
    const Reads reads = ReadsOf(translation.spirv, program.stage);
    capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
    bindings.insert(reads.bindings.begin(), reads.bindings.end());

    for (const uint32_t number : reads.places) {
        if (!IsGiven(number, program)) {
            ExpectOf(false, "a chosen program reads a register the library leaves empty, of the program", program.entry);
            printf("       the register: %u\n", number);
        }
    }

    const bool uber = program.container == "uber";

    if (program.stage == Stage::Vertex) {
        std::set<uint32_t> locations;
        std::ranges::copy_if(reads.places, std::inserter(locations, locations.end()), [](uint32_t number) { return number >= 300; });
        const std::set<uint32_t> expected = uber ? std::set<uint32_t>{ 300, 301, 302, 303, 304, 305, 306, 307, 308 } : std::set<uint32_t>{ 300, 301, 302, 303 };
        ExpectOf(locations == expected, "the locations of the vertices are those the header names", program.entry);
        ExpectOf(reads.places.count(1) && reads.places.count(4), "a vertex program reads the places and the projection", program.entry);
    } else if (uber && program.entry != 52) {
        const bool cells = program.entry % 2 == 1;
        const bool shadow = program.entry % 4 >= 2;
        ExpectOf(reads.places.count(0) && reads.places.count(2) && reads.places.count(8), "a program reads the surface, the material and the light", program.entry);
        ExpectOf((reads.places.count(112) != 0) == (shadow && !cells), "a program reads the mask when it is chosen for it", program.entry);
        ExpectOf((reads.places.count(106) != 0) == (shadow && cells) && (reads.places.count(9) != 0) == (shadow && cells), "a program reads the maps of the sun when it is chosen for them", program.entry);
        ExpectOf((reads.places.count(111) != 0) == !cells && (reads.places.count(4) != 0) == cells, "a program takes its lights where the library puts them", program.entry);
        ExpectOf((reads.bindings.count(22) != 0) == cells && (reads.bindings.count(23) != 0) == cells, "a program has the lists of the lights when it reads the cells", program.entry);
    }
}

void CheckThreads() {
    // Many threads fill their own memory from the same frame: every result is the one a single thread gets.
    const BuildingFrame frame = SomeFrame();
    const BuildingLight light = SomeLight();
    const BuildingPlacement placements[3] = {};
    const size_t size = BUILDING_SURFACE_BYTES + BUILDING_MATERIAL_BYTES + BUILDING_COORDINATES_BYTES + RECORD_BYTES + BuildingPlacesBytes(3) + BUILDING_SCENE_BYTES + BUILDING_LIGHT_BYTES;

    const auto fillAll = [&](uint32_t shader) {
        const BuildingMaterial material = SomeMaterial(shader);
        Bytes all(size);
        std::span<std::byte> rest(all);
        const auto take = [&](size_t bytes) {
            const std::span<std::byte> part = rest.first(bytes);
            rest = rest.subspan(bytes);
            return part;
        };

        bool right = FillBuildingSurface(frame, light, material, {}, take(BUILDING_SURFACE_BYTES));
        right = FillBuildingMaterial(material, {}, take(BUILDING_MATERIAL_BYTES)) && right;
        right = FillBuildingCoordinates(material, {}, take(BUILDING_COORDINATES_BYTES)) && right;
        right = FillBuildingPixelRecord(frame, material, {}, {}, take(RECORD_BYTES)) && right;
        right = FillBuildingPlaces(frame, placements, material, take(BuildingPlacesBytes(3))) && right;
        right = FillBuildingScene(frame, take(BUILDING_SCENE_BYTES)) && right;
        right = FillBuildingLight(frame, light, material, take(BUILDING_LIGHT_BYTES)) && right;
        return right ? all : Bytes();
    };

    constexpr uint32_t ROUNDS = 400;
    std::vector<Bytes> expected;

    for (const uint32_t shader : DRAWN) {
        expected.push_back(fillAll(shader));
    }

    const unsigned count = std::max(2u, std::thread::hardware_concurrency());
    std::vector<uint32_t> wrong(count, 0);
    std::vector<std::thread> threads;

    for (unsigned t = 0; t < count; t++) {
        threads.emplace_back([&, t] {
            for (uint32_t round = 0; round < ROUNDS; round++) {
                const size_t kind = (t + round) % std::size(DRAWN);
                const Bytes mine = fillAll(DRAWN[kind]);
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
    Expect(expected[0] != expected[6], "different shaders give different bytes");
}

} // namespace

uint32_t RunBuildingChecks() {
    g_failures = 0;
    CheckChoice();
    CheckSizes();
    CheckFrameBlocks();
    CheckGroupFogs();
    CheckGlow();
    CheckLamps();
    CheckShadows();
    CheckPlaces();
    CheckSurface();
    CheckShaders();
    CheckRecords();
    CheckThreads();
    return g_failures;
}

uint32_t RunBuildingFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;
    const auto programs = AllPrograms();
    uint32_t checked = 0;
    std::set<std::tuple<std::string_view, uint32_t, Stage>> found;
    std::set<uint32_t> capabilities;
    std::set<uint32_t> bindings;
    std::error_code error;

    // Three vertex programs. For the pixels, four of each light, with fogs and without, and the two of the prepass.
    Expect(programs.size() == 3 + 16 + 2, "the count of programs that can be chosen");

    // A folder may hold the file of a stage more than once, for several versions of the interface: all are checked.
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || (name != "uber" && name != "prepassmapobj")) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        for (const auto& program : programs) {
            if (std::get<0>(program) == name && std::get<2>(program) == container.ProgramStage()) {
                CheckProgram({ std::get<0>(program), std::get<1>(program), std::get<2>(program) }, container, validator, capabilities, bindings);
                found.insert(program);
                checked++;
            }
        }
    }

    Expect(found.size() == programs.size(), "the folder has the programs of the buildings");
    printf("building programs of the folder: %u checked, %zu different; capabilities:", checked, found.size());

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("; bindings:");

    for (const uint32_t binding : bindings) {
        printf(" %u", binding);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
