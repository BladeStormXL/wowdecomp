// The checks of the programs and blocks of the models that need no file and no graphics device, and those of the programs of a
// folder. The places of the numbers and the names of the programs are written here a second time, so that a change in the library
// is seen.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <numeric>
#include <set>
#include <thread>
#include <tuple>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: models: %s\n", what);
    }
}

void ExpectOf(bool right, const char* what, uint32_t number) {
    if (!right) {
        g_failures++;
        printf("wrong: models: %s (0x%X)\n", what, number);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint32_t REFUSED = 37;
constexpr uint32_t NONE = MODEL_NOT_MOVED;
constexpr ModelBlend BLENDS[] = { ModelBlend::Opaque, ModelBlend::CutOut, ModelBlend::Blended, ModelBlend::AddedWhole, ModelBlend::Added, ModelBlend::Multiplied, ModelBlend::MultipliedTwice, ModelBlend::AddedOver };
constexpr ModelVertices VERTICES[] = { ModelVertices::Still, ModelVertices::OneBone, ModelVertices::FourBones, ModelVertices::InView };

/// A shader of the newer files: the number of its combiner and the file of its vertex program.
struct Named {
    uint16_t shader;
    uint8_t textures;
    uint32_t number;
    std::string_view vertex;
};

constexpr Named NEWER[] = {
    { 0x8000, 2, 12, "diffuse_t1_env" },
    { 0x8001, 2, 13, "diffuse_t1_env" },
    { 0x8002, 2, 14, "diffuse_t1_env" },
    { 0x8003, 3, 15, "diffuse_t1_env_t1" },
    { 0x8004, 2, 16, "diffuse_t1_env" },
    { 0x8005, 2, 13, "diffuse_t1_t1" },
    { 0x8006, 2, 16, "diffuse_t1_t1" },
    { 0x8007, 2, 17, "diffuse_t1_env" },
    { 0x8008, 2, 18, "diffuse_t1_env" },
    { 0x8009, 3, 19, "diffuse_t1_env_t1" },
    { 0x800A, 2, 20, "diffuse_t1_t1" },
    { 0x800B, 2, 21, "diffuse_t1_env" },
    { 0x800C, 2, 22, "diffuse_t1_env" },
    { 0x800D, 2, 23, "diffuse_t1_env" },
    { 0x800E, 2, 23, "diffuse_t1_t1" },
    { 0x800F, 2, 20, "diffuse_t1_t2" },
    { 0x8010, 2, 24, "diffuse_t1_env" },
    { 0x8011, 3, 25, "diffuse_t1_env_t1" },
    { 0x8012, 3, 26, "diffuse_t1" },
    { 0x8013, 1, 33, "diffuse_edgefade_t1" },
    { 0x8014, 3, 27, "diffuse_t1_env_t2" },
    { 0x8015, 2, 6, "diffuse_edgefade_t1_t2" },
    { 0x8016, 4, 28, "diffuse_t1_t2" },
    { 0x8017, 2, 29, "diffuse_t1_t1" },
    { 0x8018, 3, 25, "diffuse_t1_env_t2" },
    { 0x8019, 1, 33, "diffuse_edgefade_env" },
    { 0x801A, 3, 30, "diffuse_t1_t2_t1" },
    { 0x801B, 2, 31, "diffuse_t1_t2" },
    { 0x801C, 6, 32, "diffuse_t1_t2_t1" },
    { 0x801D, 2, 34, "diffuse_t1_t1" },
    { 0x801E, 3, 35, "diffuse_t1_t2_t3" },
    { 0x801F, 3, 35, "color_t1_t2_t3" },
    { 0x8020, 1, 0, "diffuse_t1" },
    { 0x8021, 2, 7, "diffuse_edgefade_t1_t2" },
    { 0x8022, 1, 1, "diffuse_edgefade_t1" },
    { 0x8023, 2, 36, "diffuse_edgefade_t1_t2" },
    // By parts: one texture, then two.
    { 0x0000, 1, 0, "diffuse_t1" },
    { 0x0010, 1, 1, "diffuse_t1" },
    { 0x0080, 1, 0, "diffuse_env" },
    { 0x0090, 1, 1, "diffuse_env" },
    { 0x4010, 1, 1, "diffuse_t2" },
    { 0x4090, 1, 1, "diffuse_env" },
    { 0x0000, 2, 5, "diffuse_t1_t1" },
    { 0x0001, 2, 2, "diffuse_t1_t1" },
    { 0x0002, 2, 2, "diffuse_t1_t1" },
    { 0x0003, 2, 13, "diffuse_t1_t1" },
    { 0x0004, 2, 3, "diffuse_t1_t1" },
    { 0x0005, 2, 2, "diffuse_t1_t1" },
    { 0x4006, 2, 4, "diffuse_t1_t2" },
    { 0x4007, 2, 13, "diffuse_t1_t2" },
    { 0x000E, 2, 4, "diffuse_t1_env" },
    { 0x000F, 2, 13, "diffuse_t1_env" },
    { 0x0010, 2, 11, "diffuse_t1_t1" },
    { 0x0011, 2, 6, "diffuse_t1_t1" },
    { 0x0013, 2, 8, "diffuse_t1_t1" },
    { 0x4014, 2, 7, "diffuse_t1_t2" },
    { 0x4014, 3, 7, "diffuse_t1_t2" },
    { 0x0016, 2, 9, "diffuse_t1_t1" },
    { 0x001F, 2, 10, "diffuse_t1_env" },
    { 0x0091, 2, 6, "diffuse_env_t1" },
    { 0x0099, 2, 6, "diffuse_env_env" },
};

/// The files of the combiners by number, and how many pictures each reads.
struct File {
    std::string_view container;
    uint32_t pictures;
};

constexpr std::string_view TWO = "Combiners_Uber_2_2";
constexpr std::string_view TWO_OTHER = "Combiners_Uber_2_2_No_Mod_Fog_Alpha";
constexpr std::string_view THREE = "Combiners_Uber_3_3";

File FileOf(uint32_t number) {
    switch (number) {
        case 0:
            return { "combiners_opaque", 1 };
        case 1:
            return { "combiners_mod", 1 };
        case 6:
        case 7:
        case 12:
            return { TWO_OTHER, 2 };
        case 15:
        case 19:
        case 25:
        case 27:
        case 35:
            return { THREE, 3 };
        case 26:
            return { "combiners_mod_dual_crossfade", 3 };
        case 28:
            return { "combiners_mod_masked_dual_crossfade", 4 };
        case 30:
            return { "guild", 3 };
        case 31:
            return { "guild_noborder", 2 };
        case 32:
            return { "guild_opaque", 3 };
        case 33:
            return { "combiners_mod_depth", 1 };
        case 34:
            return { "illum", 2 };
        case 36:
            return { "combiners_mod_mod_depth", 2 };
        default:
            return { TWO, 2 };
    }
}

ModelMaterial SomeMaterial(uint16_t shader, uint8_t textures = 2, ModelBlend blend = ModelBlend::Opaque) {
    ModelMaterial material;
    material.shader = shader;
    material.textureCount = textures;
    material.blend = blend;
    material.pictures = { 100, 101, 102, 103 };
    return material;
}

ModelKind SomeKind(uint16_t shader, uint8_t textures, ModelBlend blend = ModelBlend::Opaque) {
    return MakeModelKind(SomeMaterial(shader, textures, blend), ModelVertices::OneBone, {}, {});
}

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

Bytes Surface(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state = {}, const ModelQuality& quality = {}, std::span<const ModelPlacement> copies = {}) {
    const ModelPlacement one;
    const std::span<const ModelPlacement> all = copies.empty() ? std::span(&one, 1) : copies;
    return Filled(ModelSurfaceBytes(all.size()), [&](std::span<std::byte> to) { return FillModelSurface(frame, material, state, quality, all, to); }, "surface");
}

Bytes PixelRecord(const SceneFrame& frame, const ModelMaterial& material, const ModelQuality& quality = {}) {
    const ModelPixelBlocks blocks = { .surface = 1, .material = 2, .glow = 3, .cells = 4, .scene = 5, .screen = 6, .extraLight = 7, .light = 8, .shadows = 9, .unread = 10 };
    return Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillModelPixelRecord(frame, material, quality, blocks, to); }, "pixel record");
}

uint32_t NumberDrawn(const ModelMaterial& material, const ModelQuality& quality) {
    return WordAt(Filled(MODEL_MATERIAL_BYTES, [&](std::span<std::byte> to) { return FillModelMaterial(material, quality, to); }, "material"), 0);
}

uint32_t PixelEntry(const ModelKind& kind) {
    ProgramPair programs;
    return ChooseModelPrograms(kind, programs) == ModelChoice::Chosen ? programs.pixel.entry : UINT32_MAX;
}

void CheckChoice() {
    ProgramPair programs;
    ModelKind kind = SomeKind(0x0000, 1);

    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex == ProgramName{ "diffuse_t1", 9, Stage::Vertex } && programs.pixel == ProgramName{ "combiners_opaque", 777, Stage::Pixel },
        "the programs of an opaque batch");

    for (const ModelBlend blend : BLENDS) {
        kind.blend = blend;
        ExpectOf(PixelEntry(kind) == (blend <= ModelBlend::CutOut ? 777u : 773u), "the program of a blend", static_cast<uint32_t>(blend));
    }

    constexpr uint32_t ENTRIES[] = { 1, 9, 17, 145 };

    for (uint32_t i = 0; i < std::size(VERTICES); i++) {
        kind.vertices = VERTICES[i];
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex.entry == ENTRIES[i], "the vertex program", i);
    }

    // One part of the quality off at a time, for each way a batch may find its lights and its shadow.
    struct Part {
        bool ModelQuality::*part;
        uint32_t opaque;
        uint32_t opaqueByCells;
        uint32_t opaqueByMaps;
        uint32_t blended;
        uint32_t blendedByMaps;
    };

    constexpr Part PARTS[] = {
        { &ModelQuality::shadows, 777, 773, 773, 773, 773 },
        { &ModelQuality::occlusion, 777, 773, 781, 773, 781 },
        { &ModelQuality::localLights, 777, 769, 781, 769, 781 },
        { &ModelQuality::lightCells, 777, 773, 781, 769, 769 },
        { &ModelQuality::fullLight, 2313, 2309, 2317, 2309, 2317 },
        { &ModelQuality::fogs, 873, 869, 877, 869, 877 },
        { &ModelQuality::fogGrid, 777, 773, 781, 773, 781 },
        { &ModelQuality::reflections, 777, 773, 781, 773, 781 },
        { &ModelQuality::layers, 777, 773, 781, 773, 781 },
        { &ModelQuality::softEdges, 777, 773, 781, 773, 781 },
    };

    for (const Part& part : PARTS) {
        const auto entry = [&](ModelBlend blend, LightSource lights, bool maps) {
            ModelKind one = SomeKind(0x0010, 1, blend);
            one.ways = { lights, maps };
            one.quality.*part.part = false;
            return PixelEntry(one);
        };

        const uint32_t number = static_cast<uint32_t>(&part - PARTS);
        ExpectOf(entry(ModelBlend::Opaque, LightSource::Screen, false) == part.opaque, "a part switched off, opaque", number);
        ExpectOf(entry(ModelBlend::Opaque, LightSource::Screen, true) == part.opaque, "a part switched off, opaque: the mask goes before the maps", number);
        ExpectOf(entry(ModelBlend::CutOut, LightSource::Cells, false) == part.opaqueByCells, "a part switched off, opaque by cells", number);
        ExpectOf(entry(ModelBlend::Opaque, LightSource::Cells, true) == part.opaqueByMaps, "a part switched off, opaque by cells and maps", number);
        ExpectOf(entry(ModelBlend::Blended, LightSource::Screen, false) == part.blended, "a part switched off, blended", number);
        ExpectOf(entry(ModelBlend::Added, LightSource::Cells, true) == part.blendedByMaps, "a part switched off, blended with maps", number);
    }

    // An opaque batch that writes no depth has the programs of a blended one, whatever the ways are.
    for (const Part& part : PARTS) {
        for (const ModelBlend blend : { ModelBlend::Opaque, ModelBlend::CutOut }) {
            for (const LightSource lights : { LightSource::Screen, LightSource::Cells }) {
                for (const bool maps : { false, true }) {
                    ModelMaterial material = SomeMaterial(0x0010, 1, blend);
                    material.writesDepth = false;
                    ModelQuality quality;
                    quality.*part.part = false;
                    const uint32_t entry = PixelEntry(MakeModelKind(material, ModelVertices::OneBone, quality, { lights, maps }));
                    ExpectOf(entry == (maps ? part.blendedByMaps : part.blended), "a batch without a depth", static_cast<uint32_t>(&part - PARTS));
                }
            }
        }
    }

    kind = SomeKind(0x0010, 1);
    kind.quality.shadows = kind.quality.occlusion = false;
    Expect(PixelEntry(kind) == 769, "neither shadows nor occlusion: no mask");
    kind.quality.fogs = kind.quality.fullLight = false;
    Expect(PixelEntry(kind) == 2401, "the cheapest program");
    kind = SomeKind(0x0010, 1, ModelBlend::Blended);
    kind.unfogged = true;
    Expect(PixelEntry(kind) == 869, "a material without fog");
    kind.softEdge = true;
    Expect(PixelEntry(kind) == 917, "a soft edge, without fog");
    kind.unfogged = false;
    Expect(PixelEntry(kind) == 821, "a soft edge");
    kind.quality.softEdges = false;
    Expect(PixelEntry(kind) == 773, "soft edges switched off");
    kind.quality = {};
    kind.blend = ModelBlend::CutOut;
    Expect(PixelEntry(kind) == 777, "no soft edge on a batch that is not blended");
    kind.glow = true;
    Expect(PixelEntry(kind) == 969, "a glow");

    // The two files that have no program for the light of each copy.
    for (const auto& [shader, textures] : { std::pair<uint16_t, uint8_t>(0x8013, 1), std::pair<uint16_t, uint8_t>(0x8019, 1), std::pair<uint16_t, uint8_t>(0x8023, 2) }) {
        kind = SomeKind(shader, textures);
        ExpectOf(PixelEntry(kind) == 776 && ModelLightIsOfDraw(kind), "one light for the draw", shader);
        kind.blend = ModelBlend::Added;
        kind.softEdge = true;
        ExpectOf(PixelEntry(kind) == 820, "a soft edge with one light for the draw", shader);
        kind.quality.fullLight = false;
        ExpectOf(PixelEntry(kind) == 2356, "the simple light with one light for the draw", shader);
        kind.glow = true;
        ExpectOf(PixelEntry(kind) == 2356, "no glow with one light for the draw", shader);
    }

    kind = SomeKind(0x0010, 1);
    Expect(!ModelLightIsOfDraw(kind), "a light for each copy");
    kind.motion = true;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Motion && programs == ProgramPair(), "no motion");
    kind.motion = false;
    kind.prepass = true;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.pixel.container == "prepassmodel2", "the prepass has its own file");
    kind = SomeKind(0x0010, 0);
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Textures && programs == ProgramPair(), "no texture");
    kind = SomeKind(0x0010, 1, static_cast<ModelBlend>(8));
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Blend && programs == ProgramPair(), "a blend past the last");

    for (const uint16_t shader : { uint16_t(0x8024), uint16_t(0xFFFF) }) {
        std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> inputs;
        kind = SomeKind(shader, 2);
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Shader && programs == ProgramPair(), "a shader past the last", shader);
        ExpectOf(ModelPixelNumber(kind) == REFUSED && ModelPictureCount(kind) == 0 && ListModelVertexInputs(kind, inputs) == 0 && !ModelLightIsOfDraw(kind) && ModelMovedPictures(kind) == std::array<uint32_t, 2>{ NONE, NONE },
            "a refused shader needs nothing", shader);
    }
}

void CheckShaders() {
    std::set<uint32_t> numbers;

    for (const Named& named : NEWER) {
        const ModelKind kind = SomeKind(named.shader, named.textures);
        const File file = FileOf(named.number);
        ProgramPair programs;
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex.container == named.vertex && programs.pixel.container == file.container, "the programs of a shader", named.shader);
        ExpectOf(ModelPixelNumber(kind) == named.number && ModelPictureCount(kind) == file.pictures, "the number of a shader and its pictures", named.shader);
        ExpectOf(NumberDrawn(SomeMaterial(named.shader, named.textures), {}) == named.number, "the number in the block", named.shader);
        numbers.insert(named.number);
    }

    Expect(numbers.size() == REFUSED && *numbers.rbegin() == REFUSED - 1, "every combiner is checked");

    // A stock file means other things by the same numbers.
    struct Stock {
        uint16_t shader;
        uint8_t textures;
        ModelBlend blend;
        ModelChoice choice;
        uint32_t number;
        std::string_view vertex;
    };

    constexpr Stock STOCK[] = {
        { 0x8000, 2, ModelBlend::Opaque, ModelChoice::Merged, REFUSED, {} },
        { 0x8001, 2, ModelBlend::Opaque, ModelChoice::Chosen, 12, "diffuse_t1_env" },
        { 0x8002, 2, ModelBlend::Opaque, ModelChoice::Chosen, 13, "diffuse_t1_env" },
        { 0x8003, 2, ModelBlend::Opaque, ModelChoice::Chosen, 14, "diffuse_t1_env" },
        { 0x8004, 2, ModelBlend::Opaque, ModelChoice::Shader, REFUSED, {} },
        { 0x0000, 1, ModelBlend::Opaque, ModelChoice::Chosen, 0, "diffuse_t1" },
        { 0x0010, 1, ModelBlend::Blended, ModelChoice::Chosen, 1, "diffuse_t1" },
        { 0x4010, 1, ModelBlend::Blended, ModelChoice::Chosen, 1, "diffuse_t2" },
        { 0x0090, 1, ModelBlend::Added, ModelChoice::Chosen, 1, "diffuse_env" },
        { 0x0020, 1, ModelBlend::Opaque, ModelChoice::StockCombiner, REFUSED, {} },
        { 0x0030, 1, ModelBlend::Opaque, ModelChoice::StockCombiner, REFUSED, {} },
        { 0x0040, 1, ModelBlend::Opaque, ModelChoice::StockCombiner, REFUSED, {} },
        { 0x0050, 1, ModelBlend::Opaque, ModelChoice::StockCombiner, REFUSED, {} },
        { 0x0001, 2, ModelBlend::Opaque, ModelChoice::Chosen, 2, "diffuse_t1_t2" },
        { 0x000C, 2, ModelBlend::Opaque, ModelChoice::Chosen, 3, "diffuse_t1_env" },
        { 0x0003, 2, ModelBlend::Opaque, ModelChoice::Chosen, 8, "diffuse_t1_t2" },
        { 0x0003, 2, ModelBlend::CutOut, ModelChoice::StockCombiner, REFUSED, {} },
        { 0x0011, 2, ModelBlend::Blended, ModelChoice::Chosen, 6, "diffuse_t1_t2" },
        { 0x0014, 2, ModelBlend::Blended, ModelChoice::Chosen, 7, "diffuse_t1_t2" },
        { 0x0041, 2, ModelBlend::Blended, ModelChoice::Chosen, 7, "diffuse_t1_t2" },
        { 0x0044, 2, ModelBlend::Blended, ModelChoice::StockCombiner, REFUSED, {} },
        { 0x0031, 2, ModelBlend::Blended, ModelChoice::StockCombiner, REFUSED, {} },
        // Twice the first keeps its mirror; the pairs the client has no combiner for lose it.
        { 0x0049, 2, ModelBlend::Blended, ModelChoice::Chosen, 7, "diffuse_t1_env" },
        { 0x00C1, 2, ModelBlend::Blended, ModelChoice::Chosen, 7, "diffuse_env_t1" },
        { 0x0021, 2, ModelBlend::Blended, ModelChoice::Chosen, 6, "diffuse_t1_t2" },
        { 0x0029, 2, ModelBlend::Blended, ModelChoice::Chosen, 6, "diffuse_t1_t2" },
        { 0x00A1, 2, ModelBlend::Blended, ModelChoice::Chosen, 6, "diffuse_t1_t2" },
        { 0x00BB, 2, ModelBlend::Opaque, ModelChoice::Chosen, 6, "diffuse_t1_t2" },
        { 0x0048, 2, ModelBlend::Blended, ModelChoice::Chosen, 6, "diffuse_t1_t2" },
    };

    for (const Stock& stock : STOCK) {
        ModelKind kind = SomeKind(stock.shader, stock.textures, stock.blend);
        kind.numbering = ModelNumbering::Stock;
        ProgramPair programs;
        ExpectOf(ChooseModelPrograms(kind, programs) == stock.choice && programs.vertex.container == stock.vertex && ModelPixelNumber(kind) == stock.number, "a shader of a stock file", stock.shader);
        ExpectOf(stock.choice == ModelChoice::Chosen || programs == ProgramPair(), "a refused stock shader leaves no program", stock.shader);
    }

    // The textures that the two transforms move.
    struct Moved {
        uint16_t shader;
        uint8_t textures;
        std::array<uint32_t, 2> pictures;
    };

    constexpr Moved MOVED[] = {
        { 0x0010, 1, { 0, NONE } },
        { 0x4010, 1, { NONE, 0 } },
        { 0x0090, 1, { NONE, NONE } },
        { 0x0011, 2, { 0, NONE } },
        { 0x4011, 2, { 0, 1 } },
        { 0x000E, 2, { 0, NONE } },
        { 0x0091, 2, { 1, NONE } },
        { 0x0099, 2, { NONE, NONE } },
        { 0x8003, 3, { 0, NONE } },
        { 0x8012, 3, { 0, NONE } },
        { 0x8014, 3, { 0, 2 } },
        { 0x8015, 2, { 0, 1 } },
        { 0x8016, 4, { 0, 3 } },
        { 0x8018, 3, { 0, 2 } },
        { 0x8019, 1, { NONE, NONE } },
        { 0x801A, 3, { 0, 1 } },
        { 0x801B, 2, { 0, 1 } },
        { 0x801F, 3, { NONE, 0 } },
        { 0x8022, 1, { 0, NONE } },
        // Fewer textures than the shader reads: none past them is named.
        { 0x8014, 1, { 0, NONE } },
        { 0x8014, 2, { 0, NONE } },
        { 0x8016, 3, { 0, NONE } },
        { 0x8015, 1, { 0, NONE } },
    };

    for (const Moved& moved : MOVED) {
        ExpectOf(ModelMovedPictures(SomeKind(moved.shader, moved.textures)) == moved.pictures, "the textures that move", moved.shader);
    }

    // Without its mirror or its other layers: which shader stands for it.
    struct Lessened {
        uint16_t shader;
        uint8_t textures;
        ModelBlend blend;
        uint32_t withoutMirror;
        uint32_t withoutLayers;
    };

    constexpr Lessened LESSENED[] = {
        { 0x8000, 2, ModelBlend::Opaque, 0, 0 },
        { 0x8000, 2, ModelBlend::Blended, 0, 0 },
        { 0x8001, 2, ModelBlend::CutOut, 0, 0 },
        { 0x8003, 3, ModelBlend::Opaque, 15, 0 },
        { 0x8004, 2, ModelBlend::Blended, 1, 1 },
        { 0x8005, 2, ModelBlend::Opaque, 13, 0 },
        { 0x4011, 2, ModelBlend::Blended, 6, 6 },
        { 0x4011, 2, ModelBlend::Opaque, 6, 0 },
        { 0x4013, 2, ModelBlend::Added, 8, 8 },
        { 0x4016, 2, ModelBlend::Blended, 9, 1 },
        { 0x0090, 1, ModelBlend::Blended, 1, 1 },
        { 0x8012, 3, ModelBlend::Blended, 26, 26 },
        { 0x8013, 1, ModelBlend::Blended, 33, 33 },
        { 0x801C, 6, ModelBlend::Opaque, 32, 32 },
        { 0x801E, 3, ModelBlend::Opaque, 35, 35 },
        { 0x8023, 2, ModelBlend::Opaque, 36, 36 },
    };

    for (const Lessened& one : LESSENED) {
        const ModelMaterial material = SomeMaterial(one.shader, one.textures, one.blend);

        for (const bool layers : { false, true }) {
            ModelQuality quality;
            (layers ? quality.layers : quality.reflections) = false;
            const uint32_t number = layers ? one.withoutLayers : one.withoutMirror;
            const ModelKind kind = MakeModelKind(material, ModelVertices::OneBone, quality, {});
            ProgramPair programs;
            ExpectOf(NumberDrawn(material, quality) == number, "a shader with a part of the quality off", one.shader);
            ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.pixel.container == FileOf(number).container && ModelPictureCount(kind) == FileOf(number).pictures, "and its program", one.shader);
        }
    }

    // The coordinates of the first texture stay its own.
    ModelKind kind = SomeKind(0x0091, 2);
    kind.quality.layers = false;
    ProgramPair programs;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex.container == "diffuse_env", "a mirror that is the first layer stays");
    kind = SomeKind(0x8015, 2);
    kind.quality.layers = false;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex.container == "diffuse_edgefade_t1", "an edge that fades stays");
}

void CheckVertexInputs() {
    using enum ModelVertexData;

    struct Inputs {
        uint16_t shader;
        uint8_t textures;
        ModelVertices vertices;
        std::vector<ModelVertexData> inputs;
    };

    const Inputs all[] = {
        { 0x0010, 1, ModelVertices::Still, { Place, Normal, Coordinates1 } },
        { 0x0010, 1, ModelVertices::OneBone, { Place, Weights, Bones, Normal, Coordinates1 } },
        { 0x4011, 2, ModelVertices::FourBones, { Place, Weights, Bones, Normal, Coordinates1, Coordinates2 } },
        { 0x000E, 2, ModelVertices::OneBone, { Place, Weights, Bones, Normal, Coordinates1, Coordinates2 } },
        { 0x4010, 1, ModelVertices::InView, { Place, Normal, Coordinates1, Coordinates2 } },
        { 0x0099, 2, ModelVertices::Still, { Place, Normal } },
        { 0x8019, 1, ModelVertices::Still, { Place, Normal } },
        { 0x801E, 3, ModelVertices::FourBones, { Place, Weights, Bones, Normal, Coordinates1, Coordinates2, Coordinates3 } },
        { 0x801F, 3, ModelVertices::Still, { Place, Colour, Coordinates1, Coordinates2, Coordinates3 } },
    };

    for (const Inputs& one : all) {
        std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> inputs;
        ModelKind kind = SomeKind(one.shader, one.textures);
        kind.vertices = one.vertices;
        const uint32_t count = ListModelVertexInputs(kind, inputs);
        ExpectOf(std::ranges::equal(std::span(inputs).first(count), one.inputs), "what a vertex program reads", one.shader);
    }
}

void CheckSizes() {
    const SceneFrame frame = SomeFrame();
    const ModelMaterial material = SomeMaterial(0x4011);
    const ModelPlacement copies[2] = {};
    const ModelBone bones[6] = {};

    Expect(ModelSurfaceBytes(3) == (28 + 3 * 8) * ROW && ModelPlacesBytes(2, 3) == (15 + 2 * 4 * 3) * ROW && ModelPlacesBytes(2, 0) == (15 + 2 * 2 * 3) * ROW, "the sizes of a draw's blocks");
    Expect(ModelBonesAt(0, 3) == 18 * ROW && ModelBonesAt(1, 3) == (18 + 12) * ROW && ModelBonesAt(1, 0) == (18 + 6) * ROW, "where the bones of a copy start");
    CheckRefused(MODEL_SCENE_BYTES, [&](std::span<std::byte> to) { return FillModelScene(frame, to); }, "short scene");
    CheckRefused(MODEL_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillModelLight(frame, {}, to); }, "short light");
    CheckRefused(ModelSurfaceBytes(2), [&](std::span<std::byte> to) { return FillModelSurface(frame, material, {}, {}, copies, to); }, "short surface");
    CheckRefused(ModelPlacesBytes(2, 3), [&](std::span<std::byte> to) { return FillModelPlaces(frame, {}, copies, 3, bones, to); }, "short places");
    CheckRefused(ModelPlacesBytes(2, 3), [&](std::span<std::byte> to) { return FillModelPlacesWithoutBones(frame, {}, copies, 3, to); }, "short places without bones");
    CheckRefused(MODEL_MATERIAL_BYTES, [&](std::span<std::byte> to) { return FillModelMaterial(material, {}, to); }, "short material");
    CheckRefused(MODEL_EDGE_FADE_BYTES, [&](std::span<std::byte> to) { return FillModelEdgeFade(material, to); }, "short edge fade");
    CheckRefused(MODEL_GLOW_BYTES, [&](std::span<std::byte> to) { return FillModelGlow({}, to); }, "short glow");
    CheckRefused(RECORD_BYTES, [&](std::span<std::byte> to) { return FillModelPixelRecord(frame, material, {}, {}, to); }, "short pixel record");
    CheckRefused(RECORD_BYTES, [&](std::span<std::byte> to) { return FillModelVertexRecord(frame, {}, to); }, "short vertex record");

    // As many copies as a block has rows for, and one more.
    const std::vector<ModelPlacement> many(MODEL_MAX_COPIES + 1);
    Bytes room(ModelSurfaceBytes(many.size()), UNTOUCHED);
    Expect(!FillModelSurface(frame, material, {}, {}, {}, room) && !FillModelSurface(frame, material, {}, {}, many, room), "the surface of no copy and of too many");
    Expect(FillModelSurface(frame, material, {}, {}, std::span(many).first(MODEL_MAX_COPIES), room), "a whole block of lights");

    const std::vector<ModelBone> manyBones(MODEL_MAX_MATRICES);
    room.assign(ModelPlacesBytes(2, MODEL_MAX_MATRICES), UNTOUCHED);
    const auto placesOf = [&](size_t count, uint32_t bonesOfCopy, size_t given) { return FillModelPlaces(frame, {}, std::span(many).first(count), bonesOfCopy, std::span(manyBones).first(given), room); };
    Expect(!placesOf(0, 1, 0) && !placesOf(1, 3, 2) && !placesOf(2, 3, 5) && !placesOf(1, 0, 1) && !placesOf(1, MODEL_MAX_MATRICES, MODEL_MAX_MATRICES), "no copy, or bones that are not as many as said");
    Expect(!placesOf(MODEL_MAX_COPIES + 1, 0, 0) && !placesOf(2, MODEL_MAX_MATRICES / 2, MODEL_MAX_MATRICES), "too many copies, or too many matrices");
    Expect(!FillModelPlacesWithoutBones(frame, {}, many, 0, room) && !FillModelPlacesWithoutBones(frame, {}, std::span(many).first(1), UINT32_MAX, room), "the same without the bones");
    Expect(room == Bytes(room.size(), UNTOUCHED), "refused places leave the memory");
    Expect(placesOf(1, MODEL_MAX_MATRICES - 1, MODEL_MAX_MATRICES - 1) && placesOf(MODEL_MAX_COPIES, 0, 0), "a whole block of bones, and of copies");
}

void CheckScene() {
    SceneFrame frame = SomeFrame();
    std::vector<Fog> fogs(MAX_FOGS - 3);
    fogs[0].density = 0.003f;
    frame.frame.fogs = std::span(fogs).first(2);
    const auto sceneOf = [&] { return Filled(MODEL_SCENE_BYTES, [&](std::span<std::byte> to) { return FillModelScene(frame, to); }, "scene"); };
    const auto buildingScene = [&] { return Filled(BUILDING_SCENE_BYTES, [&](std::span<std::byte> to) { return FillBuildingScene(frame, to); }, "the buildings' scene"); };
    constexpr size_t FOG_ROWS = 14;
    const Bytes scene = sceneOf();
    const std::set<size_t> others = RowsThatDiffer(scene, buildingScene());
    Expect(!others.empty() && *others.begin() >= 10 * FOG_ROWS && *others.rbegin() < 12 * FOG_ROWS, "the scene is the buildings' but for the last two fogs");

    // They draw no fog of their own: density 0, weight 1. Their colours are white and the grey whose double is 1.
    for (const auto& [fog, value] : { std::pair<size_t, float>(11, 1.0f), std::pair<size_t, float>(10, 0.5f) }) {
        const size_t row = fog * FOG_ROWS;
        ExpectOf(FloatAt(scene, row, 2) == 0.0f && FloatAt(scene, row + 12, 3) == 1.0f && FloatAt(scene, row + 3, 0) == value && FloatAt(scene, row + 3, 1) == value && FloatAt(scene, row + 3, 2) == value, "a fog of one colour",
            static_cast<uint32_t>(fog));
    }

    frame.frame.fogs = fogs;
    Expect(sceneOf() != buildingScene(), "nine fogs leave room for both");
    frame.groupFogs = std::span(fogs).first(1);
    Expect(sceneOf() == buildingScene(), "ten leave none, and the list stays whole");

    frame = SomeFrame();
    const Bytes light = Filled(MODEL_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillModelLight(frame, {}, to); }, "light");
    Expect(light == Filled(GROUND_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillGroundLight(frame.frame, to); }, "the ground's light"), "the light of a copy without its own is the ground's");
}

void CheckSurface() {
    SceneFrame frame = SomeFrame();
    ModelMaterial material = SomeMaterial(0x4011);
    ModelState state;
    state.weights = { 0.5f, 0.25f, 0.125f };

    const Bytes plain = Surface(frame, material, state);
    Expect(RowsAreZero(plain, 0, 2) && RowIs(plain, 3, 0.0f, 0.0f, 0.0f, 1.0f) && RowsAreZero(plain, 4, 4), "a frame without fogs still counts one");
    Expect(RowIs(plain, 5, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(plain, 6, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(plain, 7, 0.5f, 0.25f, 0.125f, 0.0f) && RowsAreZero(plain, 8, 10), "nothing fades, no mirror, the weights");
    Expect(RowIs(plain, 11, 1.0f, 1.0f, 1.0f, 0.0f) && RowIs(plain, 13, 1.0f, 1.0f, 1.0f, 0.0f) && RowsAreZero(plain, 14, 17) && RowIs(plain, 18, 1.0f, 1.0f, 0.0f, 0.0f) && RowsAreZero(plain, 19, 23), "no colours of its own");
    Expect(RowIs(plain, 24, 0.5f, 0.25f, 0.125f, 0.0f) && RowIs(plain, 25, 1.0f, 1.0f, 1.0f, 0.0f) && WordsAre(plain, 26, 1, 1, 0, 0) && RowsAreZero(plain, 27, 27), "the weights again, all of the fog, lit, opaque");

    // The alpha, the fog grid and how the fog acts, in a frame without fogs, then in one that has some.
    constexpr uint32_t ALPHAS[] = { 1, 2, 0, 4, 4, 0, 0, 0 };
    constexpr float BY_GRID[] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 2.0f, 3.0f, 4.0f };
    constexpr float BY_LIST[] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 4.0f };
    constexpr float COLOURS[] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 11.0f, 10.0f, 0.0f };
    const Fog fogs[6] = {};

    for (uint32_t i = 0; i < std::size(BLENDS); i++) {
        material.blend = BLENDS[i];
        frame.frame.fogs = {};
        Bytes surface = Surface(frame, material);
        ExpectOf(WordAt(surface, 26 * ROW) == ALPHAS[i] && FloatAt(surface, 1, 3) == (i >= 2 ? 1.0f : 0.0f) && RowIs(surface, 2, BY_GRID[i], 0.0f, 0.0f, 0.0f) && FloatAt(surface, 0, 2) == 0.0f, "a blend without a list of fogs", i);
        frame.frame.fogs = std::span(fogs).first(2);
        surface = Surface(frame, material);
        ExpectOf(FloatAt(surface, 1, 3) == (i >= 2 && COLOURS[i] == 0.0f ? 1.0f : 0.0f) && FloatAt(surface, 2, 0) == BY_LIST[i] && FloatAt(surface, 0, 2) == COLOURS[i] && FloatAt(surface, 0, 0) == 0.0f, "a blend with a list of fogs", i);
        ExpectOf(RowIs(surface, 3, 1.0f, 0.0f, 0.0f, 2.0f), "the two fogs of a frame", i);

        state = {};
        state.fogShare = 0.0f;
        surface = Surface(frame, material, state);
        ExpectOf(FloatAt(surface, 2, 0) == BY_GRID[i] && FloatAt(surface, 25, 2) == 0.0f && FloatAt(surface, 0, 0) == 2.0f, "a blend that takes no fog of the list", i);
    }

    // With no room for the white fog the list leaves what multiplies alone.
    const std::vector<Fog> many(MAX_FOGS - 2);
    frame.frame.fogs = many;
    material.blend = ModelBlend::Multiplied;
    Bytes surface = Surface(frame, material);
    Expect(FloatAt(surface, 2, 0) == 2.0f && FloatAt(surface, 25, 2) == 0.0f && FloatAt(surface, 1, 3) == 1.0f, "no place for the white fog");
    frame.frame.fogs = std::span(fogs).first(2);

    // The fogs of the groups take the grid away from what multiplies when the state names one of them, and only then.
    SceneFrame grouped = SomeFrame();
    grouped.groupFogs = std::span(fogs).first(1);

    for (const ModelBlend blend : { ModelBlend::Multiplied, ModelBlend::MultipliedTwice }) {
        material.blend = blend;
        const uint32_t number = static_cast<uint32_t>(blend);
        ModelState one;
        surface = Surface(grouped, material, one);
        ExpectOf(FloatAt(surface, 1, 3) == 1.0f && FloatAt(surface, 2, 0) == BY_GRID[number] && FloatAt(surface, 0, 2) == 0.0f, "a fog of a group that the state does not name", number);
        one.fogs[0] = GroupFog(grouped, 0);
        one.fogCount = 1;
        surface = Surface(grouped, material, one);
        ExpectOf(FloatAt(surface, 1, 3) == 0.0f && FloatAt(surface, 2, 0) == 0.0f && FloatAt(surface, 0, 2) == COLOURS[number], "a fog of a group that the state names", number);
        one.fogShare = 0.0f;
        ExpectOf(FloatAt(Surface(grouped, material, one), 1, 3) == 1.0f, "none of a fog of a group", number);
    }

    material = SomeMaterial(0x4011);
    material.writesDepth = false;
    Expect(FloatAt(Surface(frame, material), 1, 3) == 1.0f, "a batch without a depth reads the grid");
    material.unfogged = true;
    surface = Surface(frame, material);
    Expect(FloatAt(surface, 1, 3) == 1.0f && FloatAt(surface, 25, 2) == 0.0f, "a material without fog takes the grid alone");
    material.unfogged = false;
    ModelQuality quality;
    quality.fogGrid = false;
    Expect(FloatAt(Surface(frame, material, {}, quality), 1, 3) == 0.0f, "the fog grid is switched off");
    quality = {};
    quality.fogs = false;
    Expect(FloatAt(Surface(frame, material, {}, quality), 25, 2) == 0.0f, "a picture without fog");
    state = {};
    state.fogs = { 1, 0, 0, 0 };
    state.fogCount = 1;
    state.fogShare = 0.25f;
    surface = Surface(frame, material, state);
    Expect(FloatAt(surface, 0, 0) == 1.0f && FloatAt(surface, 0, 2) == 1.0f && FloatAt(surface, 25, 2) == 0.25f, "a fog of its own, and a share of it");

    material.unlit = true;
    Expect(WordsAre(Surface(frame, material), 26, 1, 0, 0, 0), "a material without light");
    state = {};
    state.drawnShare = 0.75f;
    surface = Surface(frame, material, state);
    Expect(RowIs(surface, 5, 0.0f, 0.75f, 0.0f, 0.0f) && WordsAre(surface, 27, 1, 0, 0, 0), "a share of the pixels");

    // The fade near what is behind: two numbers of the material, in two places nothing else of the block shares.
    const auto rowOfFade = [&](const Bytes& of, float rate, float power) { return RowIs(of, 25, rate, power, 1.0f, 0.0f); };
    material = SomeMaterial(0x0010, 1);
    material.blend = ModelBlend::Added;
    material.depthFade = { 0.1f, 2.5f };
    const Bytes hard = Surface(frame, material);
    Expect(rowOfFade(hard, 1.0f, 1.0f), "a material that does not fade by depth keeps its bytes, whatever its numbers");
    material.softEdge = true;
    surface = Surface(frame, material);
    Expect(rowOfFade(surface, 0.1f, 2.5f) && RowsThatDiffer(surface, hard) == std::set<size_t>{ 25 }, "the rate and the power of a record, and no other row");
    material.depthFade = {};
    Expect(rowOfFade(Surface(frame, material), 0.6666667f, 1.5f), "a material without a record fades over a yard and a half");
    material.depthFade.power = 0.0f;
    Expect(rowOfFade(Surface(frame, material), 0.6666667f, 1.0e-6f), "a power of 0 is never given");

    // Which picture mirrors the surroundings.
    for (const auto& [shader, mirror] : { std::pair<uint16_t, float>(0x0011, 0.0f), std::pair<uint16_t, float>(0x0091, 1.0f), std::pair<uint16_t, float>(0x000E, 2.0f), std::pair<uint16_t, float>(0x0099, 3.0f), std::pair<uint16_t, float>(0x8014, 2.0f), std::pair<uint16_t, float>(0xFFFF, 0.0f) }) {
        ExpectOf(FloatAt(Surface(frame, SomeMaterial(shader)), 6, 1) == mirror, "the picture that mirrors", shader);
    }

    quality = {};
    quality.reflections = false;
    Expect(FloatAt(Surface(frame, SomeMaterial(0x000E), {}, quality), 6, 1) == 0.0f, "no mirror when it is switched off");

    material = SomeMaterial(0x801E, 3);
    material.constantColour = { 0.25f, 0.5f, 0.75f };
    material.constantAlpha = 0.625f;
    material.tabard = { Vector3{ 0.1f, 0.2f, 0.3f }, Vector3{ 0.4f, 0.5f, 0.6f }, Vector3{ 0.7f, 0.8f, 0.9f } };
    surface = Surface(frame, material);
    Expect(RowIs(surface, 7, 0.25f, 0.5f, 0.75f, 0.625f) && RowIs(surface, 24, 1.0f, 1.0f, 1.0f, 0.0f), "the colour of number 35 takes the place of the weights");
    Expect(RowIs(surface, 11, 0.1f, 0.2f, 0.3f, 0.0f) && RowIs(surface, 12, 0.4f, 0.5f, 0.6f, 0.0f) && RowIs(surface, 13, 0.7f, 0.8f, 0.9f, 0.0f), "the colours of a tabard");
}

void CheckLights() {
    const SceneFrame frame = SomeFrame();
    Light room;
    room.skyAmbient = { 0.9f, 0.8f, 0.7f };
    room.sunColour = { 0.6f, 0.5f, 0.4f };
    room.highlightColour = { 0.3f, 0.2f, 0.1f };
    ModelPlacement copies[3];
    copies[1].light = &room;
    copies[2].highlight = { 0.5f, 0.25f, 0.125f };
    const Bytes surface = Surface(frame, SomeMaterial(0x0010, 1), {}, {}, copies);

    for (size_t i = 0; i < std::size(copies); i++) {
        const Bytes light = Filled(MODEL_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillModelLight(frame, copies[i], to); }, "light");
        const auto at = surface.begin() + static_cast<ptrdiff_t>((28 + 8 * i) * ROW);
        ExpectOf(std::equal(at, at + 8 * ROW, light.begin()), "the light of a copy is the start of its light block", static_cast<uint32_t>(i));
    }

    Expect(RowIs(surface, 36, 0.9f, 0.8f, 0.7f, FloatAt(surface, 36, 3)) && FloatAt(surface, 42, 0) == 0.6f && FloatAt(surface, 43, 0) == 0.3f, "the light of a room: its sky, its sun, its shine");
    bool brighter = true;

    for (size_t row = 0; row < 8; row++) {
        for (size_t number = 0; number < 3; number++) {
            const float added = row < 3 ? (number == 0 ? 0.5f : number == 1 ? 0.25f : 0.125f) : 0.0f;
            brighter = brighter && Near(FloatAt(surface, 44 + row, number), FloatAt(surface, 28 + row, number) + added);
        }
    }

    Expect(brighter, "a highlight adds to the three ambient colours alone");
}

void CheckPlaces() {
    const SceneFrame frame = SomeFrame();
    ModelState state;
    state.colour = { 0.25f, 0.5f, 0.75f };
    state.alpha = 0.625f;
    state.transforms[0] = { { 1.0f, 2.0f }, { 3.0f, 4.0f }, { 5.0f, 6.0f } };
    state.transforms[1] = { { 7.0f, 8.0f }, { 9.0f, 10.0f }, { 11.0f, 12.0f } };

    // Turned a quarter around the height, made twice as large, moved to (15, 18, 33).
    ModelPlacement copies[2];
    copies[1].toGround.m = { 0.0f, 2.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 15.0f, 18.0f, 33.0f, 1.0f };
    ModelBone bones[4];

    for (size_t i = 0; i < std::size(bones); i++) {
        std::iota(bones[i].rows.begin(), bones[i].rows.end(), static_cast<float>(100 * i));
    }

    const Bytes places = Filled(ModelPlacesBytes(2, 2), [&](std::span<std::byte> to) { return FillModelPlaces(frame, state, copies, 2, bones, to); }, "places");
    Expect(RowsAreZero(places, 0, 2) && RowsAreZero(places, 8, 11) && RowsAreZero(places, 13, 14), "no clip plane, no room, nothing added");
    Expect(RowIs(places, 3, 1.0f, 2.0f, 0.0f, 5.0f) && RowIs(places, 4, 3.0f, 4.0f, 0.0f, 6.0f) && RowIs(places, 5, 7.0f, 8.0f, 0.0f, 11.0f) && RowIs(places, 6, 9.0f, 10.0f, 0.0f, 12.0f), "how the coordinates move");
    Expect(RowIs(places, 7, 0.25f, 0.5f, 0.75f, 0.625f) && WordsAre(places, 12, 3, 0, 0, 0), "the colour, and the matrices of a copy");
    Expect(RowIs(places, 15, 0.0f, -1.0f, 0.0f, 20.0f) && RowIs(places, 16, 0.0f, 0.0f, 1.0f, -30.0f) && RowIs(places, 17, 1.0f, 0.0f, 0.0f, -10.0f), "a model at the origin goes through the view alone");
    Expect(RowIs(places, 24, -2.0f, 0.0f, 0.0f, 2.0f) && RowIs(places, 25, 0.0f, 0.0f, 2.0f, 3.0f) && RowIs(places, 26, 0.0f, -2.0f, 0.0f, 5.0f), "a model that is turned, moved and made larger");

    for (const auto& [row, first] : { std::pair<size_t, float>(18, 0.0f), std::pair<size_t, float>(21, 100.0f), std::pair<size_t, float>(27, 200.0f), std::pair<size_t, float>(30, 300.0f) }) {
        ExpectOf(RowIs(places, row, first, first + 1.0f, first + 2.0f, first + 3.0f) && RowIs(places, row + 2, first + 8.0f, first + 9.0f, first + 10.0f, first + 11.0f), "a bone, row by row", static_cast<uint32_t>(row));
    }

    copies[1].bonesToView = true;
    state.inRoom = true;
    const Bytes still = Filled(ModelPlacesBytes(2, 0), [&](std::span<std::byte> to) { return FillModelPlaces(frame, state, copies, 0, {}, to); }, "places without bones");
    Expect(WordsAre(still, 12, 2, 0, 0, 0) && RowIs(still, 1, 1.0f, 0.0f, 0.0f, 0.0f), "a copy without bones has one, and stands in a room");

    for (const size_t row : { 18, 21, 24 }) {
        ExpectOf(RowIs(still, row, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(still, row + 1, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(still, row + 2, 0.0f, 0.0f, 1.0f, 0.0f), "what moves nothing", static_cast<uint32_t>(row));
    }
}

/// The bones written by the caller, from several threads, each its own copy.
void CheckBonesApart() {
    const SceneFrame frame = SomeFrame();
    ModelState state;
    state.alpha = 0.5f;
    constexpr uint32_t COPIES = 16;
    constexpr uint32_t BONES = 40;
    std::vector<ModelPlacement> copies(COPIES);
    std::vector<ModelBone> bones(COPIES * BONES);

    for (uint32_t i = 0; i < COPIES; i++) {
        copies[i].toGround.m[12] = static_cast<float>(i);
    }

    for (size_t i = 0; i < bones.size(); i++) {
        bones[i].rows.fill(static_cast<float>(i) + 0.5f);
    }

    const size_t size = ModelPlacesBytes(COPIES, BONES);
    const Bytes whole = Filled(size, [&](std::span<std::byte> to) { return FillModelPlaces(frame, state, copies, BONES, bones, to); }, "places with their bones");
    Bytes apart = Filled(size, [&](std::span<std::byte> to) { return FillModelPlacesWithoutBones(frame, state, copies, BONES, to); }, "places without their bones");
    size_t kept = 0;
    size_t written = 0;

    for (uint32_t i = 0; i < COPIES; i++) {
        const auto at = apart.begin() + static_cast<ptrdiff_t>(ModelBonesAt(i, BONES));
        kept += static_cast<size_t>(std::count(at, at + static_cast<ptrdiff_t>(BONES * sizeof(ModelBone)), UNTOUCHED));
    }

    for (size_t at = 0; at < size; at++) {
        written += apart[at] == whole[at];
    }

    Expect(kept == COPIES * BONES * sizeof(ModelBone), "the form without the bones leaves theirs alone");
    Expect(written >= size - kept, "and writes the rest");

    std::vector<std::thread> threads;
    bool filled = false;
    apart.assign(size, UNTOUCHED);

    for (uint32_t i = 0; i < COPIES; i++) {
        threads.emplace_back([&, i] { std::memcpy(apart.data() + ModelBonesAt(i, BONES), bones.data() + i * BONES, BONES * sizeof(ModelBone)); });
    }

    filled = FillModelPlacesWithoutBones(frame, state, copies, BONES, apart);

    for (std::thread& thread : threads) {
        thread.join();
    }

    Expect(filled && apart == whole, "the two ways give the same bytes");
    Expect(Filled(ModelPlacesBytes(COPIES, 0), [&](std::span<std::byte> to) { return FillModelPlacesWithoutBones(frame, state, copies, 0, to); }, "places of a model without bones") ==
            Filled(ModelPlacesBytes(COPIES, 0), [&](std::span<std::byte> to) { return FillModelPlaces(frame, state, copies, 0, {}, to); }, "places of a model without bones"),
        "and the same for a model without bones");
}

void CheckMaterialBlocks() {
    ModelMaterial material = SomeMaterial(0x8015);
    const auto edgeOf = [&] { return Filled(MODEL_EDGE_FADE_BYTES, [&](std::span<std::byte> to) { return FillModelEdgeFade(material, to); }, "edge fade"); };
    Expect(RowIs(edgeOf(), 0, 1.0f, 0.0f, 1.0f, 0.0f), "an edge that fades with the cosine");
    for (const uint16_t shader : { 0x8013, 0x8019, 0x8022, 0x8023 }) {
        material.shader = shader;
        Expect(RowIs(edgeOf(), 0, 1.0f, 0.0f, 1.0f, 0.0f), "the same for the other shaders that fade");
    }
    material.shader = 0x8021;
    Expect(RowIs(edgeOf(), 0, 0.72f, 0.385f, 1.22f, 0.0f), "a dome of mist without a record is gone before it is seen edge on");
    material.edgeFade = { 0.25f, 0.75f, 3.0f };
    Expect(RowIs(edgeOf(), 0, 0.25f, 0.75f, 3.0f, 0.0f), "the numbers of a file as they are");
    material.edgeFade = { 0.5f, 0.5f, 0.0f };
    Expect(RowIs(edgeOf(), 0, 0.5f, 0.5f, 1.0e-6f, 0.0f), "a power of 0 is a number all the same");

    ModelGlow glow;
    glow.dark = { 0.1f, 0.2f, 0.3f };
    glow.middle = { 0.4f, 0.5f, 0.6f };
    glow.bright = { 0.7f, 0.8f, 0.9f };
    glow.middleAt = 0.375f;
    glow.edge = { 1.1f, 1.2f, 1.3f };
    glow.edgePower = 2.5f;
    glow.share = 0.75f;
    const auto glowOf = [&] { return Filled(MODEL_GLOW_BYTES, [&](std::span<std::byte> to) { return FillModelGlow(glow, to); }, "glow"); };
    Bytes block = glowOf();
    Expect(RowIs(block, 0, 0.1f, 0.2f, 0.3f, 0.0f) && RowIs(block, 1, 0.4f, 0.5f, 0.6f, 0.0f) && RowIs(block, 2, 0.7f, 0.8f, 0.9f, 0.375f) && RowIs(block, 3, 1.1f, 1.2f, 1.3f, 2.5f), "the colours of a glow");
    Expect(RowsAreZero(block, 4, 5) && RowIs(block, 6, 1.0f, 0.75f, 1.0f, 0.0f), "no plane, and the share");
    glow.alphaByBrightness = true;
    glow.middleAt = 0.0f;
    glow.edgePower = 0.0f;
    block = glowOf();
    Expect(FloatAt(block, 3, 3) == 1.0e-6f, "a power of 0 of the edge is a number all the same");
    Expect(FloatAt(block, 5, 3) == 1.0f && FloatAt(block, 2, 3) > 0.0f, "the alpha by the brightness, and a middle at 0 that divides by no 0");
    glow.middleAt = 1.0f;
    Expect(FloatAt(glowOf(), 2, 3) < 1.0f, "a middle at 1 neither");
}

void CheckRecords() {
    constexpr uint32_t BLACK = 10;
    constexpr uint32_t GREY = 11;
    constexpr uint32_t WHITE = 20;
    constexpr uint32_t GREY_TWICE = 21;
    const SceneFrame frame = SomeFrame();
    ModelMaterial material = SomeMaterial(0x4011);
    Bytes record = PixelRecord(frame, material);

    // Surface 0, material 1, glow 2, cells 4, scene 5, screen 6, extra light 7, light 8, shadows 9; the others unread.
    constexpr uint64_t PIXEL[16] = { 1, 2, 3, 10, 4, 5, 6, 7, 8, 9, 10, 10, 10, 10, 10, 10 };

    for (uint32_t i = 0; i < 16; i++) {
        ExpectOf(AddressAt(record, i * sizeof(uint64_t)) == PIXEL[i], "the address of a pixel block", i);
    }

    Expect(ImageAt(record, 0) == 100 && ImageAt(record, 1) == 101 && ImageAt(record, 2) == BLACK && ImageAt(record, 3) == BLACK, "the pictures that a shader reads");
    Expect(ImageAt(record, 10) == 18 && SamplerAt(record, 10) == 19 && ImageAt(record, 11) == 4 && ImageAt(record, 12) == 3 && ImageAt(record, 16) == 7 && ImageAt(record, 23) == 5 && ImageAt(record, 24) == 12, "the pictures of the passes");
    Expect(ImageAt(record, 6) == 15 && SamplerAt(record, 6) == 16 && ImageAt(record, 5) == BLACK && ImageAt(record, 63) == BLACK, "the maps of the sun, and a register that is not read");
    Expect(SamplerAt(record, 0) == 8 && SamplerAt(record, 1) == 8 && SamplerAt(record, 2) == 9 && SamplerAt(record, 11) == 9, "a texture that repeats, and the clamped rest");
    Expect(ImageAt(PixelRecord(frame, SomeMaterial(0x8016, 4)), 3) == 103, "a shader of four pictures");

    for (uint32_t clamp = 0; clamp < 4; clamp++) {
        constexpr uint32_t SAMPLERS[] = { 8, 13, 14, 17 };
        material.clampU[1] = clamp & 1;
        material.clampV[1] = clamp & 2;
        record = PixelRecord(frame, material);
        ExpectOf(SamplerAt(record, 1) == SAMPLERS[clamp] && SamplerAt(record, 0) == 8, "the sampler of a texture", clamp);
    }

    ModelQuality quality;
    quality.localLights = false;
    record = PixelRecord(frame, material, quality);
    Expect(ImageAt(record, 11) == BLACK && ImageAt(record, 23) == BLACK, "no local lights: the black picture");
    material.blend = ModelBlend::Blended;
    record = PixelRecord(frame, material);
    Expect(ImageAt(record, 11) == BLACK && ImageAt(record, 23) == BLACK && ImageAt(record, 24) == 12, "a blended batch never takes the lights of the screen");

    for (const ModelBlend blend : { ModelBlend::Opaque, ModelBlend::CutOut }) {
        material.blend = blend;
        material.writesDepth = false;
        record = PixelRecord(frame, material);
        Expect(ImageAt(record, 11) == BLACK && ImageAt(record, 23) == BLACK && ImageAt(record, 24) == 12, "nor does one that writes no depth");
        material.writesDepth = true;
        Expect(ImageAt(PixelRecord(frame, material), 11) == 4, "one that writes its depth does");
    }

    // A texture that is missing, and a mirror that is switched off: what stands for it by what it does.
    struct Missing {
        uint16_t shader;
        uint8_t textures;
        std::array<uint32_t, 3> missing;
        std::array<uint32_t, 3> noMirror;
    };

    constexpr Missing MISSING[] = {
        { 0x4011, 2, { GREY, WHITE, BLACK }, { 100, 101, BLACK } },
        { 0x4014, 2, { GREY, GREY_TWICE, BLACK }, { 100, 101, BLACK } },
        { 0x4016, 2, { GREY, GREY, BLACK }, { 100, 101, BLACK } },
        { 0x0008, 2, { GREY, WHITE, BLACK }, { 100, BLACK, BLACK } },
        { 0x4013, 2, { GREY, BLACK, BLACK }, { 100, 101, BLACK } },
        { 0x8003, 3, { GREY, GREY, BLACK }, { 100, GREY, 102 } },
        { 0x8014, 3, { GREY, GREY, BLACK }, { 100, GREY, 102 } },
        { 0x801A, 3, { GREY, BLACK, BLACK }, { 100, 101, 102 } },
        { 0x801E, 3, { GREY, WHITE, WHITE }, { 100, 101, 102 } },
    };
    quality = {};
    quality.reflections = false;

    for (const Missing& one : MISSING) {
        ModelMaterial some = SomeMaterial(one.shader, one.textures);
        const Bytes noMirror = PixelRecord(frame, some, quality);
        some.pictures.fill(MODEL_NO_PICTURE);
        const Bytes missing = PixelRecord(frame, some);

        for (uint32_t i = 0; i < 3; i++) {
            ExpectOf(ImageAt(missing, i) == one.missing[i], "a texture that is missing", one.shader);
            ExpectOf(ImageAt(noMirror, i) == one.noMirror[i], "a mirror that is switched off", one.shader);
        }
    }

    // The first texture, by the blend: what adds nothing, multiplies by nothing, or is not seen.
    constexpr uint32_t FIRST[] = { GREY, GREY, GREY, BLACK, BLACK, WHITE, GREY, BLACK };

    for (uint32_t i = 0; i < std::size(BLENDS); i++) {
        ModelMaterial some = SomeMaterial(0x0010, 1, BLENDS[i]);
        some.pictures.fill(MODEL_NO_PICTURE);
        ExpectOf(ImageAt(PixelRecord(frame, some), 0) == FIRST[i], "the first texture missing", i);
    }

    record = PixelRecord(frame, SomeMaterial(0x8016, 3));
    Expect(ImageAt(record, 2) == 102 && ImageAt(record, 3) == WHITE, "a mask past the textures of the batch hides nothing");
    Expect(ImageAt(PixelRecord(frame, SomeMaterial(0x8014, 1)), 1) == GREY && ImageAt(PixelRecord(frame, SomeMaterial(0x8014, 1)), 2) == BLACK, "textures past those of the batch are missing");
    Expect(ModelPictureCount(SomeKind(0x8014, 1)) == 3, "the count is that of the programs");

    record = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillModelVertexRecord(frame, { 1, 2, 3, 4 }, to); }, "vertex record");
    Expect(AddressAt(record, 0) == 1 && AddressAt(record, 8) == 2 && AddressAt(record, 16) == 4 && AddressAt(record, 24) == 4 && AddressAt(record, 32) == 3 && AddressAt(record, 40) == 4, "the addresses of the vertex blocks");
}

void CheckThreads() {
    // Many threads fill their own memory from the same frame: every result is the one a single thread gets.
    const SceneFrame frame = SomeFrame();
    const ModelPlacement copies[3] = {};
    const ModelBone bones[6] = {};
    const size_t size = ModelSurfaceBytes(3) + ModelPlacesBytes(3, 2) + MODEL_MATERIAL_BYTES + MODEL_EDGE_FADE_BYTES + RECORD_BYTES + MODEL_SCENE_BYTES;

    const auto fillAll = [&](const Named& named) {
        const ModelMaterial material = SomeMaterial(named.shader, named.textures);
        Bytes all(size);
        std::span<std::byte> rest(all);
        const auto take = [&](size_t bytes) {
            const std::span<std::byte> part = rest.first(bytes);
            rest = rest.subspan(bytes);
            return part;
        };

        bool right = FillModelSurface(frame, material, {}, {}, copies, take(ModelSurfaceBytes(3)));
        right = FillModelPlaces(frame, {}, copies, 2, bones, take(ModelPlacesBytes(3, 2))) && right;
        right = FillModelMaterial(material, {}, take(MODEL_MATERIAL_BYTES)) && right;
        right = FillModelEdgeFade(material, take(MODEL_EDGE_FADE_BYTES)) && right;
        right = FillModelPixelRecord(frame, material, {}, {}, take(RECORD_BYTES)) && right;
        right = FillModelScene(frame, take(MODEL_SCENE_BYTES)) && right;
        return right ? all : Bytes();
    };

    constexpr uint32_t ROUNDS = 400;
    std::vector<Bytes> expected;

    for (const Named& named : NEWER) {
        expected.push_back(fillAll(named));
    }

    const unsigned count = std::max(2u, std::thread::hardware_concurrency());
    std::vector<uint32_t> wrong(count, 0);
    std::vector<std::thread> threads;

    for (unsigned t = 0; t < count; t++) {
        threads.emplace_back([&, t] {
            for (uint32_t round = 0; round < ROUNDS; round++) {
                const size_t kind = (t + round) % std::size(NEWER);
                const Bytes mine = fillAll(NEWER[kind]);
                wrong[t] += mine.empty() || mine != expected[kind];
            }
        });
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    Expect(std::accumulate(wrong.begin(), wrong.end(), 0u) == 0, "fills from several threads at once");
    Expect(expected[0] != expected[3], "different shaders give different bytes");
}

/// The entry of a pixel file is a sum: whether this part is in it.
bool Has(uint32_t entry, uint32_t part, uint32_t of) {
    return entry % of >= part;
}

/// The registers the library gives a value of their own, in the numbers of Reads.
bool IsGiven(uint32_t number, const ProgramName& program) {
    if (program.stage == Stage::Vertex) {
        return number == 0 || number == 1 || number == 4 || number >= 300;
    }

    // Those of the maps that stay, 7 and 8, and of a change of colours, 15, 17 and 18, are named by the programs and never read: the
    // blocks switch off what does.
    static const std::set<uint32_t> ALWAYS = { 0, 1, 5, 6, 7, 8, 100, 101, 102, 103, 111, 112, 115, 116, 117, 118, 123, 200, 201, 202, 203, 211, 212, 213, 214, 215 };
    static const std::set<uint32_t> CELLS = { 4, 124 };
    static const std::set<uint32_t> MAPS = { 9, 106, 107, 108, 206 };
    const bool cells = Has(program.entry, 4, 8);
    return ALWAYS.count(number) || (cells && CELLS.count(number)) || (cells && Has(program.entry, 8, 16) && MAPS.count(number)) || (Has(program.entry, 48, 96) && (number == 110 || number == 210)) ||
        (Has(program.entry, 192, 384) && number == 2);
}

using ProgramSet = std::set<std::tuple<std::string_view, uint32_t, Stage>>;

/// Every program the choice can give, with a kind that gets each of the vertex ones.
ProgramSet AllPrograms(std::vector<std::pair<ProgramName, ModelKind>>& vertexKinds) {
    ProgramSet programs;

    for (const Named& named : NEWER) {
        for (const ModelBlend blend : { ModelBlend::Opaque, ModelBlend::Blended }) {
            for (uint32_t parts = 0; parts < 4096; parts++) {
                ModelKind kind = SomeKind(named.shader, named.textures, blend);
                kind.quality.shadows = !(parts & 1);
                kind.quality.occlusion = !(parts & 2);
                kind.quality.localLights = !(parts & 4);
                kind.quality.lightCells = !(parts & 8);
                kind.quality.fullLight = !(parts & 16);
                kind.quality.fogs = !(parts & 32);
                kind.softEdge = parts & 64;
                kind.glow = parts & 128;
                kind.ways.lights = parts & 256 ? LightSource::Cells : LightSource::Screen;
                kind.ways.shadowMaps = parts & 512;
                kind.vertices = VERTICES[parts >> 10];
                ProgramPair pair;

                if (ChooseModelPrograms(kind, pair) != ModelChoice::Chosen) {
                    ExpectOf(false, "a shader of the files is chosen", named.shader);
                    continue;
                }

                if (programs.insert({ pair.vertex.container, pair.vertex.entry, Stage::Vertex }).second) {
                    vertexKinds.push_back({ pair.vertex, kind });
                }

                programs.insert({ pair.pixel.container, pair.pixel.entry, Stage::Pixel });
            }
        }
    }

    return programs;
}

/// One program of a file of the folder, translated: it is what the choice takes it for, and the library fills what it reads.
void CheckProgram(const ProgramName& program, const std::vector<std::pair<ProgramName, ModelKind>>& vertexKinds, const Container& container, const Validator& validator, std::set<uint32_t>& capabilities, std::set<uint32_t>& bindings) {
    std::vector<std::byte> inside;
    Translation translation;
    std::string message;

    if (!container.Present(program.entry) || !container.Program(program.entry, inside, nullptr)) {
        ExpectOf(false, "the folder has the entry a batch takes", program.entry);
        printf("       the file: %.*s\n", static_cast<int>(program.container.size()), program.container.data());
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
            printf("       the file and the register: %.*s %u\n", static_cast<int>(program.container.size()), program.container.data(), number);
        }
    }

    const auto has = [&](uint32_t place) { return reads.places.count(place) != 0; };

    if (program.stage == Stage::Vertex) {
        // The locations are 0 to the count the library gives, and no more.
        const auto kind = std::ranges::find(vertexKinds, program, &std::pair<ProgramName, ModelKind>::first);
        std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> inputs;
        const uint32_t count = ListModelVertexInputs(kind->second, inputs);
        const uint32_t located = static_cast<uint32_t>(std::ranges::count_if(reads.places, [](uint32_t number) { return number >= 300; }));
        ExpectOf(located == count && *reads.places.rbegin() == 300 + count - 1, "the locations of the vertices are those of the list", program.entry);
        ExpectOf(has(0) && has(4), "a vertex program reads the places and the projection", program.entry);
        ExpectOf(has(1) == (program.container.find("edgefade") != std::string_view::npos), "an edge fade is read where the header says", program.entry);
        return;
    }

    const bool cells = Has(program.entry, 4, 8);
    const bool shadow = Has(program.entry, 8, 16);
    ExpectOf(has(0) && has(8), "a program reads the surface and the light", program.entry);
    ExpectOf(has(1) == (program.container == TWO || program.container == TWO_OTHER || program.container == THREE), "the number is read by the files of several combiners", program.entry);
    ExpectOf(has(112) == (shadow && !cells), "a program reads the mask when it is chosen for it", program.entry);
    ExpectOf(has(106) == (shadow && cells) && has(9) == (shadow && cells), "a program reads the maps of the sun when it is chosen for them", program.entry);
    ExpectOf(has(111) == !cells && has(4) == cells, "a program takes its lights where the library puts them", program.entry);
    ExpectOf(has(110) == Has(program.entry, 48, 96), "a soft edge reads the depth of the view", program.entry);
    ExpectOf(has(2) == Has(program.entry, 192, 384), "a glow reads its block", program.entry);
    ExpectOf((reads.bindings.count(22) != 0) == cells && (reads.bindings.count(23) != 0) == cells, "a program has the lists of the lights when it reads the cells", program.entry);

    // The pictures of a batch, no more than the library counts.
    uint32_t pictures = 0;

    for (uint32_t i = 0; i < MODEL_MAX_PICTURES; i++) {
        pictures += has(100 + i);
    }

    for (const Named& named : NEWER) {
        if (FileOf(named.number).container == program.container) {
            ExpectOf(pictures == FileOf(named.number).pictures, "a program reads as many pictures as the library says", named.shader);
        }
    }
}

} // namespace

uint32_t RunModelChecks() {
    g_failures = 0;
    CheckChoice();
    CheckShaders();
    CheckVertexInputs();
    CheckSizes();
    CheckScene();
    CheckSurface();
    CheckLights();
    CheckPlaces();
    CheckBonesApart();
    CheckMaterialBlocks();
    CheckRecords();
    CheckThreads();
    return g_failures;
}

uint32_t RunModelFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;
    std::vector<std::pair<ProgramName, ModelKind>> vertexKinds;
    const ProgramSet programs = AllPrograms(vertexKinds);
    uint32_t checked = 0;
    ProgramSet found;
    std::set<uint32_t> capabilities;
    std::set<uint32_t> bindings;
    std::error_code error;

    // Sixteen vertex files with four programs each. Of the pixels, four ways to find the lights, three with a soft edge, each with
    // fogs and without, with a glow and without, and for both lights; the two files of one light have no glow.
    Expect(programs.size() == 16 * 4 + 11 * 7 * 8 + 2 * 7 * 4, "the count of programs that can be chosen");

    // A folder may hold the file of a stage more than once, for several versions of the interface: all are checked.
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();
        const auto isOne = [&](const auto& program) { return std::ranges::equal(std::get<0>(program), name, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }); };

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || std::ranges::none_of(programs, isOne)) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        for (const auto& program : programs) {
            if (isOne(program) && std::get<2>(program) == container.ProgramStage()) {
                CheckProgram({ std::get<0>(program), std::get<1>(program), std::get<2>(program) }, vertexKinds, container, validator, capabilities, bindings);
                found.insert(program);
                checked++;
            }
        }
    }

    // Which files are not there.
    for (const auto& program : programs) {
        if (!found.count(program) && std::get<1>(program) == 777) {
            printf("       the folder has no %.*s\n", static_cast<int>(std::get<0>(program).size()), std::get<0>(program).data());
        }
    }

    Expect(found.size() == programs.size(), "the folder has the programs of the models");
    printf("model programs of the folder: %u checked, %zu different; capabilities:", checked, found.size());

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
