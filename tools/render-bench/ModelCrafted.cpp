#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <vector>
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/models/ModelDrawnBatches.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/ModelStockShaders.h"
#include "tools/render-bench/ModelUse.h"

// Small files written here to ask for much: lists that lie on one another, a long name every record has, sections
// that share their indices, chains of aliases. Bytes changed at random in a file of the game never make one. Each file
// has a twin that differs only where the harm is, and that must be read.

namespace {

using namespace Formats::Models;

constexpr size_t SEQUENCE_SIZE = 0x40;
constexpr size_t BONE_SIZE = 0x58;
constexpr size_t TEXTURE_SIZE = 0x10;
constexpr size_t VERTEX_SIZE = 0x30;
/// What a refused file may add to the memory of the process.
constexpr uint64_t ROOM = 64ull * 1024 * 1024;

struct Crafted {
    std::vector<std::byte> bytes;

    template <class T>
    void Put(size_t at, T value) {
        memcpy(bytes.data() + at, &value, sizeof(T));
    }

    void Array(size_t at, uint32_t count, size_t offset) {
        this->Put<uint32_t>(at, count);
        this->Put<uint32_t>(at + 4, static_cast<uint32_t>(offset));
    }

    /// More bytes at the end, all zero; gives where they start.
    size_t More(size_t size) {
        const size_t at = bytes.size();
        bytes.resize(at + size);
        return at;
    }
};

Crafted Model() {
    Crafted file;
    file.More(HEADER_SIZE);
    file.Put<uint32_t>(0, MAGIC_MD20);
    file.Put<uint32_t>(HEADER_VERSION, STOCK_VERSION);
    return file;
}

size_t Sequences(Crafted& file, uint32_t count, uint32_t flags) {
    const size_t at = file.More(count * SEQUENCE_SIZE);
    file.Array(0x1C, count, at);

    for (uint32_t i = 0; i < count; i++) {
        file.Put<uint32_t>(at + i * SEQUENCE_SIZE + 0xC, flags);
        file.Put<uint16_t>(at + i * SEQUENCE_SIZE + 0x3C, 0xFFFF);
        file.Put<uint16_t>(at + i * SEQUENCE_SIZE + 0x3E, static_cast<uint16_t>(i));
    }

    return at;
}

size_t Bones(Crafted& file, uint32_t count) {
    const size_t at = file.More(count * BONE_SIZE);
    file.Array(0x2C, count, at);

    for (uint32_t i = 0; i < count; i++) {
        const size_t bone = at + i * BONE_SIZE;
        file.Put<uint32_t>(bone, 0xFFFFFFFF);
        file.Put<uint16_t>(bone + 8, ModelBones::NO_PARENT);

        for (const size_t track : { 0x10, 0x24, 0x38 }) {
            file.Put<uint16_t>(bone + track + 2, ModelTrackBase::NO_LOOP);
        }
    }

    return at;
}

/// One bone whose translation has a list of keys for each sequence, all of them the same keys. The twin: the first
/// list alone has keys. On a loop, the first list is the only one read.
Crafted ModelOfLists(bool harm, bool loop, uint64_t& asks) {
    constexpr uint32_t LISTS = 4000;
    constexpr uint32_t KEYS = 40000;
    Crafted file = Model();
    Sequences(file, LISTS, ModelSequence::F_KEYS_HELD);
    const size_t bone = Bones(file, 1);
    const size_t loops = file.More(4);
    file.Array(0x14, 1, loops);
    const size_t times = file.More(LISTS * 8);
    const size_t values = file.More(LISTS * 8);
    const size_t keys = file.More(KEYS * sizeof(C3Vector));
    file.Array(bone + 0x14, LISTS, times);
    file.Array(bone + 0x1C, LISTS, values);

    if (loop) {
        file.Put<uint16_t>(bone + 0x12, 0);
    }

    for (uint32_t i = 0; i < (harm ? LISTS : 1); i++) {
        file.Array(times + i * 8, KEYS, keys);
        file.Array(values + i * 8, KEYS, keys);
    }

    asks = static_cast<uint64_t>(LISTS) * KEYS * (4 + sizeof(C3Vector));
    return file;
}

/// Textures that all have one long name. The twin: the first one alone.
Crafted ModelOfNames(bool harm, uint64_t& asks) {
    constexpr uint32_t TEXTURES = 20000;
    constexpr uint32_t LENGTH = 600000;
    Crafted file = Model();
    const size_t textures = file.More(TEXTURES * TEXTURE_SIZE);
    const size_t name = file.More(LENGTH);
    std::fill(file.bytes.begin() + static_cast<ptrdiff_t>(name), file.bytes.end(), std::byte('a'));
    file.Array(0x50, TEXTURES, textures);

    for (uint32_t i = 0; i < (harm ? TEXTURES : 1); i++) {
        file.Array(textures + i * TEXTURE_SIZE + 8, LENGTH, name);
    }

    asks = static_cast<uint64_t>(TEXTURES) * LENGTH;
    return file;
}

/// Sequences where each is an alias of the next. The twin: each is an alias of the last.
Crafted ModelOfAliases(bool harm, uint64_t& asks) {
    constexpr uint32_t SEQUENCES = 60000;
    Crafted file = Model();
    const size_t sequences = Sequences(file, SEQUENCES, ModelSequence::F_KEYS_HELD | ModelSequence::F_ALIAS);
    file.Put<uint32_t>(sequences + (SEQUENCES - 1) * SEQUENCE_SIZE + 0xC, ModelSequence::F_KEYS_HELD);

    for (uint32_t i = 0; i + 1 < SEQUENCES; i++) {
        file.Put<uint16_t>(sequences + i * SEQUENCE_SIZE + 0x3E, static_cast<uint16_t>(harm ? i + 1 : SEQUENCES - 1));
    }

    asks = 0;
    return file;
}

/// Many bones whose translation has its keys in the file of the one sequence.
constexpr uint32_t LATE_BONES = 2000;
constexpr uint32_t LATE_KEYS = 50000;

Crafted ModelOfLateKeys(bool harm) {
    Crafted file = Model();
    Sequences(file, 1, 0);
    const size_t bones = Bones(file, LATE_BONES);
    const size_t lists = file.More(LATE_BONES * 16);

    for (uint32_t i = 0; i < LATE_BONES; i++) {
        file.Array(bones + i * BONE_SIZE + 0x14, 1, lists + i * 16);
        file.Array(bones + i * BONE_SIZE + 0x1C, 1, lists + i * 16 + 8);
        file.Array(lists + i * 16, harm || !i ? LATE_KEYS : 0, 0);
        file.Array(lists + i * 16 + 8, harm || !i ? LATE_KEYS : 0, 0);
    }

    return file;
}

/// A model of one bone and one vertex, for the skin below.
Crafted ModelOfOneVertex() {
    Crafted file = Model();
    Bones(file, 1);
    file.Array(0x3C, 1, file.More(VERTEX_SIZE));
    file.Array(0x78, 1, file.More(2));
    return file;
}

/// Sections that all have the same indices. The twin: the first one alone.
Crafted SkinOfSections(bool harm, uint64_t& asks) {
    constexpr uint32_t SECTIONS = 20000;
    constexpr uint32_t INDICES = 65535;
    Crafted file;
    file.More(SKIN_HEADER_SIZE);
    file.Put<uint32_t>(0, MAGIC_SKIN);
    file.Array(0x04, 1, file.More(4));
    file.Array(0x0C, INDICES, file.More(INDICES * 2));
    file.Array(0x14, 1, file.More(4));
    const size_t sections = file.More(SECTIONS * SKIN_SECTION_SIZE);
    file.Array(0x1C, SECTIONS, sections);

    for (uint32_t i = 0; i < SECTIONS; i++) {
        file.Put<uint16_t>(sections + i * SKIN_SECTION_SIZE + 6, 1);
        file.Put<uint16_t>(sections + i * SKIN_SECTION_SIZE + 0xA, static_cast<uint16_t>(harm || !i ? INDICES : 0));
        file.Put<uint16_t>(sections + i * SKIN_SECTION_SIZE + 0x10, 1);
    }

    asks = static_cast<uint64_t>(SECTIONS) * INDICES * 2;
    return file;
}

/// A model of two bones and one vertex, which moves with the second one; `harm`: and with the second of its list too.
Crafted ModelOfFourBones(bool harm) {
    Crafted file = Model();
    Bones(file, 2);
    const size_t vertex = file.More(VERTEX_SIZE);
    file.Array(0x3C, 1, vertex);
    file.Put<uint8_t>(vertex + 0xC, harm ? 128 : 255);
    file.Put<uint8_t>(vertex + 0xD, harm ? 127 : 0);
    // Bones 7 and 300 are none of the model.
    const size_t list = file.More(8);
    file.Array(0x78, 4, list);
    file.Put<uint16_t>(list, 1);
    file.Put<uint16_t>(list + 2, 7);
    file.Put<uint16_t>(list + 4, 300);
    return file;
}

/// One triangle of a vertex of the model, which names the four places of the list of bones from `bone` on.
Crafted SkinOfFourBones(uint16_t modelVertex = 0, uint16_t influences = 4, uint16_t bone = 0) {
    Crafted file;
    file.More(SKIN_HEADER_SIZE);
    file.Put<uint32_t>(0, MAGIC_SKIN);
    const size_t vertices = file.More(4);
    file.Array(0x04, 1, vertices);
    file.Put<uint16_t>(vertices, modelVertex);
    file.Array(0x0C, 3, file.More(8));
    const size_t bones = file.More(4);
    file.Array(0x14, 1, bones);

    for (uint8_t k = 0; k < 4; k++) {
        file.Put<uint8_t>(bones + k, k);
    }

    const size_t section = file.More(SKIN_SECTION_SIZE);
    file.Array(0x1C, 1, section);
    file.Put<uint16_t>(section + 6, 1);
    file.Put<uint16_t>(section + 0xA, 3);
    file.Put<uint16_t>(section + 0xC, 4);
    file.Put<uint16_t>(section + 0xE, bone);
    file.Put<uint16_t>(section + 0x10, influences);
    return file;
}

/// A model of 300 bones and a vertex that moves with the first of its list.
Crafted ModelOfManyBones(uint16_t named) {
    Crafted file = Model();
    Bones(file, 300);
    const size_t vertex = file.More(VERTEX_SIZE);
    file.Array(0x3C, 1, vertex);
    file.Put<uint8_t>(vertex + 0xC, 255);
    const size_t list = file.More(8);
    file.Array(0x78, 4, list);
    file.Put<uint16_t>(list, named);
    return file;
}

/// A collision of one face, with as many normals.
Crafted ModelOfNormals(uint32_t normals) {
    Crafted file = Model();
    file.Array(0xD8, 3, file.More(8));
    file.Array(0xE0, 1, file.More(sizeof(C3Vector)));
    file.Array(0xE8, normals, file.More(normals * sizeof(C3Vector)));
    return file;
}

/// Two ribbons and two emitters, of one texture and one material. `harm`: the first of each names what is not there.
Crafted ModelOfEmitters(bool harm) {
    Crafted file = Model();
    Bones(file, 1);
    file.Array(0x50, 1, file.More(TEXTURE_SIZE));
    file.Array(0x70, 1, file.More(4));
    const size_t numbers = file.More(8);
    file.Put<uint16_t>(numbers + 2, harm ? 1 : 0);
    const size_t ribbons = file.More(2 * RIBBON_SIZE);
    file.Array(0x120, 2, ribbons);
    const size_t emitters = file.More(2 * STOCK_PARTICLE_SIZE);
    file.Array(0x128, 2, emitters);

    for (uint32_t i = 0; i < 2; i++) {
        const size_t ribbon = ribbons + i * RIBBON_SIZE;
        file.Put<uint32_t>(ribbon, i);
        file.Array(ribbon + 0x14, 1, i ? numbers : numbers + 2);
        file.Array(ribbon + 0x1C, 1, numbers);
        const size_t emitter = emitters + i * STOCK_PARTICLE_SIZE;
        file.Put<uint32_t>(emitter, i);
        file.Put<uint8_t>(emitter + 0x29, harm && !i ? 0 : ModelEmitter::TYPE_SPHERE);
        file.Put<uint16_t>(emitter + 0x16, harm ? 1 : 0);

        for (const size_t track : { 0x24, 0x38, 0x4C, 0x60, 0x84, 0x98 }) {
            file.Put<uint16_t>(ribbon + track + 2, ModelTrackBase::NO_LOOP);
        }

        for (const size_t track : { 0x34, 0x48, 0x5C, 0x70, 0x84, 0x98, 0xB0, 0xC8, 0xDC, 0xF0, 0x1C8 }) {
            file.Put<uint16_t>(emitter + track + 2, ModelTrackBase::NO_LOOP);
        }
    }

    return file;
}

/// A newer model of two materials, with a chunk of records that say how they fade by depth. `harm`: half of a record more.
Crafted ModelOfDepthFades(bool harm) {
    constexpr float NONE = std::numeric_limits<float>::infinity();
    constexpr ModelExtras::DepthFade RECORDS[] = {
        { 0.0f, 1.5f, 0, 0 }, { 0.5f, -1.0f, 0, 0 }, { NONE, 1.5f, 0, 0 }, { 0.5f, std::numeric_limits<float>::quiet_NaN(), 0, 0 }, { 0.5f, 1.5f, 2, 0 }, { 0.5f, 1.5f, 0x10000, 0 }, { 0.1f, 2.5f, 1, 0 }, { 0.3f, 3.5f, 1, 0 },
    };
    Crafted block = Model();
    block.Put<uint32_t>(HEADER_VERSION, LAST_MODERN_VERSION);
    block.Array(0x70, 2, block.More(8));
    Crafted file;
    const auto chunk = [&](const char (&tag)[5], size_t size) {
        const size_t at = file.More(8 + size);
        file.Put<uint32_t>(at, Formats::Tag(tag, Formats::TagOrder::AsRead));
        file.Put<uint32_t>(at + 4, static_cast<uint32_t>(size));
        return at + 8;
    };
    const size_t model = chunk("MD21", block.bytes.size());
    std::ranges::copy(block.bytes, file.bytes.begin() + static_cast<ptrdiff_t>(model));
    const size_t records = chunk("DBOC", sizeof(RECORDS) + (harm ? sizeof(RECORDS[0]) / 2 : 0));
    std::ranges::copy(std::as_bytes(std::span(RECORDS)), file.bytes.begin() + static_cast<ptrdiff_t>(records));
    return file;
}

PROCESS_MEMORY_COUNTERS Memory() {
    PROCESS_MEMORY_COUNTERS counters = {};
    counters.cb = sizeof(counters);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
    return counters;
}

uint64_t PeakMemory() {
    return Memory().PeakPagefileUsage;
}

/// Reads one crafted file. `why`: what the reason of its refusal must hold, or null for a file that must be read.
bool Outcome(const char* what, size_t fileBytes, uint64_t asks, const char* why, const std::function<bool(ReadReport&)>& read) {
    ReadReport report;
    report.file = "a crafted file";
    const uint64_t before = PeakMemory();
    const ULONGLONG start = GetTickCount64();
    const bool accepted = read(report);
    const ULONGLONG took = GetTickCount64() - start;
    const uint64_t grew = PeakMemory() - before;
    const std::string reason = accepted ? "read" : report.Text();
    const bool holds = why ? !accepted && reason.find(why) != std::string::npos && grew < ROOM && took < 1000 : accepted;
    printf("crafted: %s: %zu bytes, asks for %llu MB: %s; the peak of the memory grew by %.1f MB, %llu ms%s\n", what, fileBytes, static_cast<unsigned long long>(asks >> 20), reason.c_str(),
        static_cast<double>(grew) / (1024.0 * 1024.0), took, holds ? "" : ": FAULT");
    return holds;
}

bool ReadsModel(const Crafted& file, ReadReport& report) {
    ModelRandom random;
    const std::unique_ptr<ModelData> model = ReadModel(file.bytes, ModelReadContext(), report);
    return model && ModelUse(*model, random);
}

/// What a number of a stock file becomes among the newer ones, and the programs of it: the pixel number and the vertex file.
bool StockShadersAreRight() {
    using enum StockShaderAnswer;
    using Blend = ModernPrograms::ModelBlend;

    struct Row {
        uint16_t effect;
        uint32_t textures;
        Blend blend;
        StockShaderAnswer answer;
        uint32_t number;
        std::string_view vertex;
    };

    constexpr Row ROWS[] = {
        { 0x8000, 2, Blend::Opaque, Merged, 0, {} },
        { 0x8001, 2, Blend::Opaque, Drawn, 12, "diffuse_t1_env" },
        { 0x8002, 2, Blend::Opaque, Drawn, 13, "diffuse_t1_env" },
        { 0x8003, 2, Blend::Opaque, Drawn, 14, "diffuse_t1_env" },
        { 0x8004, 2, Blend::Opaque, NoProgram, 0, {} },
        { 0x0000, 1, Blend::Opaque, Drawn, 0, "diffuse_t1" },
        { 0x0010, 1, Blend::Blended, Drawn, 1, "diffuse_t1" },
        { 0x4010, 1, Blend::Blended, Drawn, 1, "diffuse_t2" },
        { 0x0090, 1, Blend::Added, Drawn, 1, "diffuse_env" },
        { 0x0020, 1, Blend::Opaque, NoProgram, 0, {} },
        { 0x0030, 1, Blend::Opaque, NoProgram, 0, {} },
        { 0x0040, 1, Blend::Opaque, NoProgram, 0, {} },
        { 0x0050, 1, Blend::Opaque, NoProgram, 0, {} },
        { 0x0001, 2, Blend::Opaque, Drawn, 2, "diffuse_t1_t2" },
        { 0x000C, 2, Blend::Opaque, Drawn, 3, "diffuse_t1_env" },
        { 0x0003, 2, Blend::Opaque, Drawn, 8, "diffuse_t1_t2" },
        { 0x0003, 2, Blend::CutOut, NoProgram, 0, {} },
        { 0x0011, 2, Blend::Blended, Drawn, 6, "diffuse_t1_t2" },
        { 0x0014, 2, Blend::Blended, Drawn, 7, "diffuse_t1_t2" },
        { 0x0041, 2, Blend::Blended, Drawn, 7, "diffuse_t1_t2" },
        { 0x0044, 2, Blend::Blended, NoProgram, 0, {} },
        { 0x0031, 2, Blend::Blended, NoProgram, 0, {} },
        // Twice the first keeps its mirror; the pairs drawn as a plain product lose it.
        { 0x0049, 2, Blend::Blended, Drawn, 7, "diffuse_t1_env" },
        { 0x00C1, 2, Blend::Blended, Drawn, 7, "diffuse_env_t1" },
        { 0x0021, 2, Blend::Blended, Drawn, 6, "diffuse_t1_t2" },
        { 0x0029, 2, Blend::Blended, Drawn, 6, "diffuse_t1_t2" },
        { 0x00A1, 2, Blend::Blended, Drawn, 6, "diffuse_t1_t2" },
        { 0x00BB, 2, Blend::Opaque, Drawn, 6, "diffuse_t1_t2" },
        { 0x0048, 2, Blend::Blended, Drawn, 6, "diffuse_t1_t2" },
    };

    bool whole = true;

    for (const Row& row : ROWS) {
        ModernPrograms::ModelKind kind;
        const StockShaderAnswer answer = FindNewerShader(row.effect, row.textures, row.blend, kind.shader);
        kind.textureCount = static_cast<uint8_t>(row.textures);
        kind.blend = row.blend;
        ModernPrograms::ProgramPair programs;
        const bool isDrawn = ModernPrograms::ChooseModelPrograms(kind, programs) == ModernPrograms::ModelChoice::Chosen;
        const bool holds = answer == row.answer && isDrawn == (answer == Drawn) && IsRefusedShader(kind.shader) == !isDrawn && programs.vertex.container == row.vertex
            && (!isDrawn || ModernPrograms::ModelPixelNumber(kind) == row.number);

        if (!holds) {
            printf("crafted: the stock shader 0x%04X with %u textures and blend %u becomes 0x%04X: FAULT\n", row.effect, row.textures, static_cast<uint32_t>(row.blend), kind.shader);
            whole = false;
        }
    }

    printf("crafted: %zu stock shaders have the number and the programs of the newer files\n", std::size(ROWS));
    return whole;
}

} // namespace

bool ModelCrafted() {
    bool whole = StockShadersAreRight();
    const PROCESS_MEMORY_COUNTERS memory = Memory();
    // What a file takes shows once it is past the difference of the two.
    printf("crafted: the process holds %.1f MB and has held %.1f MB\n", static_cast<double>(memory.PagefileUsage) / (1024.0 * 1024.0), static_cast<double>(memory.PeakPagefileUsage) / (1024.0 * 1024.0));

    for (const bool harm : { false, true }) {
        const char* const limit = harm ? "memory" : nullptr;
        uint64_t asks = 0;
        Crafted file = ModelOfLists(harm, false, asks);
        whole &= Outcome("lists of keys on one another", file.bytes.size(), harm ? asks : 0, limit, [&](ReadReport& report) { return ReadsModel(file, report); });

        file = ModelOfLists(harm, true, asks);
        whole &= Outcome("the same on a loop, whose first list alone is kept", file.bytes.size(), harm ? asks : 0, nullptr, [&](ReadReport& report) { return ReadsModel(file, report); });

        file = ModelOfNames(harm, asks);
        whole &= Outcome("textures of one long name", file.bytes.size(), harm ? asks : 0, limit, [&](ReadReport& report) { return ReadsModel(file, report); });

        file = ModelOfAliases(harm, asks);
        whole &= Outcome("a chain of aliases", file.bytes.size(), 0, harm ? "chains" : nullptr, [&](ReadReport& report) { return ReadsModel(file, report); });

        file = ModelOfLateKeys(harm);
        ReadReport modelReport;
        const std::unique_ptr<ModelData> model = ReadModel(file.bytes, ModelReadContext(), modelReport);
        const std::vector<std::byte> keysFile(static_cast<size_t>(LATE_KEYS) * sizeof(C3Vector));
        asks = harm ? static_cast<uint64_t>(LATE_BONES) * LATE_KEYS * (4 + sizeof(C3Vector)) : 0;
        whole &= Outcome("a file of keys whose lists lie on one another", keysFile.size(), asks, limit, [&](ReadReport& report) {
            const std::unique_ptr<ModelSequenceKeys> keys = model ? ReadSkeletonSequenceKeys(keysFile, *model->skeleton, 0, report) : nullptr;
            return keys && ModelUse(*keys, model->skeleton->tracks);
        });

        const Crafted under = ModelOfOneVertex();
        const std::unique_ptr<ModelData> small = ReadModel(under.bytes, ModelReadContext(), modelReport);
        file = SkinOfSections(harm, asks);
        whole &= Outcome("sections of a skin on one another", file.bytes.size(), harm ? asks : 0, limit, [&](ReadReport& report) {
            ModelCheckSink sink;
            const std::unique_ptr<ModelSkin> skin = small ? ReadModelSkin(file.bytes, under.bytes, *small, &sink, report) : nullptr;
            return skin && ModelUse(*skin, sink, *small);
        });

        const Crafted boned = ModelOfFourBones(harm);
        const std::unique_ptr<ModelData> four = ReadModel(boned.bytes, ModelReadContext(), modelReport);
        file = SkinOfFourBones();
        whole &= Outcome("a vertex that names bones the model does not have", file.bytes.size(), 0, harm ? "a weight on bone 7" : nullptr, [&](ReadReport& report) {
            ModelCheckSink sink;
            ModelReadNotes notes;
            const std::unique_ptr<ModelSkin> skin = four ? ReadModelSkin(file.bytes, boned.bytes, *four, &sink, report, &notes) : nullptr;
            constexpr uint8_t EXPECTED[4] = { 1, 0, 0, 0 };
            return skin && ModelUse(*skin, sink, *four) && notes.idleBonesPastEnd == 2 && !memcmp(sink.vertices[0].bones, EXPECTED, sizeof(EXPECTED));
        });

        file = ModelOfNormals(harm ? 5 : 1);
        whole &= Outcome("a collision with more normals than faces", file.bytes.size(), 0, nullptr, [&](ReadReport& report) {
            const std::unique_ptr<ModelData> solid = ReadModel(file.bytes, ModelReadContext(), report);
            return solid && solid->collisionIndices.size() == 3 && solid->collisionNormals.size() == 1;
        });

        file = ModelOfEmitters(harm);
        whole &= Outcome("a ribbon with a texture the model does not have, an emitter of no type", file.bytes.size(), 0, nullptr, [&](ReadReport& report) {
            const std::unique_ptr<ModelData> left = ReadModel(file.bytes, ModelReadContext(), report);
            const size_t expected = harm ? 1 : 2;
            return left && left->ribbons.size() == expected && left->ribbons.back().id == 1 && left->emitters.size() == expected && left->emitters.back().id == 1
                && left->emitters.back().textures[0] == (harm ? ModelEmitter::NO_TEXTURE : 0);
        });

        file = ModelOfDepthFades(harm);
        whole &= Outcome("records of a fade by depth, of which one is sound", file.bytes.size(), 0, harm ? "DBOC of 136 bytes" : nullptr, [&](ReadReport& report) {
            const std::unique_ptr<ModelData> faded = ReadModel(file.bytes, ModelReadContext(), report);

            if (!faded || !faded->extras || faded->extras->depthFades.size() != 1) {
                return false;
            }

            // A batch of each material: the second one has the record.
            constexpr ModelBatch BATCHES[] = { { .material = 0 }, { .material = 1 } };
            ModelSkin skin;
            skin.batches = BATCHES;
            const ModelDrawnBatches batches = FindDrawnBatches(*faded, skin);
            const auto fadeOf = [&](size_t batch) { return ModelFilePrograms::MaterialOf(*faded, batches, batches.batches[batch]).depthFade; };
            return batches.batches.size() == 2 && fadeOf(0).rate == ModernPrograms::MODEL_UNTUNED_DEPTH_RATE && fadeOf(0).power == ModernPrograms::MODEL_UNTUNED_DEPTH_POWER && fadeOf(1).rate == 0.1f
                && fadeOf(1).power == 2.5f;
        });

        const auto drawn = [&](const char* what, uint16_t named, const Crafted& skinFile, const char* why) {
            const Crafted large = ModelOfManyBones(named);
            const std::unique_ptr<ModelData> many = ReadModel(large.bytes, ModelReadContext(), modelReport);
            whole &= Outcome(what, skinFile.bytes.size(), 0, harm ? why : nullptr, [&](ReadReport& report) {
                ModelCheckSink sink;
                const std::unique_ptr<ModelSkin> skin = many ? ReadModelSkin(skinFile.bytes, large.bytes, *many, &sink, report) : nullptr;
                return skin && ModelUse(*skin, sink, *many);
            });
        };
        drawn("a vertex that moves with a bone past the first 256", harm ? 256 : 255, SkinOfFourBones(), "a weight on bone 256");
        drawn("a vertex past the end of the model", 0, SkinOfFourBones(harm ? 3 : 0), "vertex 0 is the vertex 3");
        drawn("a section that follows a bone the model does not have", harm ? 300 : 299, SkinOfFourBones(0, 0), "300");
        drawn("a section that follows a place past the list of bones", 0, SkinOfFourBones(0, 0, harm ? 4 : 0), "its list of bones at 4 of 4");
    }

    fflush(stdout);
    return whole;
}
