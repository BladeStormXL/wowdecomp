#include "engine/models/data/ModelRead.h"
#include <cmath>
#include "engine/models/data/ModelReadParts.h"

// See ModelRead.h: which reader a file goes to, and the readers of the small files.

using namespace ModelReading;
using namespace Formats::Models;

namespace {

bool IsNewer(uint32_t version) {
    return version >= FIRST_MODERN_VERSION && version <= LAST_MODERN_VERSION;
}

/// The model block of a file and its version; refuses a file that has none, or of a version no reader knows.
bool FindVersion(Bytes file, ReadReport& report, Source& source, bool& chunked, uint32_t& version) {
    source.report = &report;

    if (!FindModelBlock(file, source, chunked) || source.block.size() < HEADER_SIZE || Load<uint32_t>(source.block) != MAGIC_MD20) {
        return report.Refuse("model: the file has no model block, or one shorter than its header");
    }

    source.report = &report;
    version = Load<uint32_t>(source.block, HEADER_VERSION);

    if (version != STOCK_VERSION && !IsNewer(version)) {
        return report.Refuse("model: version " + std::to_string(version) + ", and the client reads " + std::to_string(STOCK_VERSION) + " and " + std::to_string(FIRST_MODERN_VERSION) + " to "
                                 + std::to_string(LAST_MODERN_VERSION), source.place + HEADER_VERSION, source.chunk);
    }

    return true;
}

std::unique_ptr<ModelSequenceKeys> ReadKeys(Bytes file, std::span<const ModelSequence> sequences, std::span<const std::span<const ModelLateKeys>> lateKeys, const ModelTrackCounts& counts, uint32_t sequence,
                                            ReadReport& report, ModelReadNotes* notes) {
    ModelReadNotes local;
    ModelReadNotes& all = notes ? *notes : local;

    if (sequence >= sequences.size()) {
        report.Refuse("keys: sequence " + std::to_string(sequence) + " of " + std::to_string(sequences.size()));
        return nullptr;
    }

    if (sequences[sequence].flags & ModelSequence::F_KEYS_HELD) {
        return nullptr;
    }

    Source parts[ModelLateKeys::PART_COUNT];

    if (!FindKeysParts(file, report, all, parts)) {
        return nullptr;
    }

    return ReadLateKeys(parts, sequence < lateKeys.size() ? lateKeys[sequence] : std::span<const ModelLateKeys>(), counts, sequence, all);
}

} // namespace

bool ReadModelFacts(Bytes file, ModelFileFacts& facts, ReadReport& report) {
    Source source;

    if (!FindVersion(file, report, source, facts.chunked, facts.version)) {
        return false;
    }

    facts.skeletonFile = 0;

    if (facts.chunked) {
        constexpr uint32_t SKELETON_FILE = Formats::Tag("SKID", Formats::TagOrder::AsRead);
        Formats::ChunkWalk walk(file);

        for (Formats::Chunk chunk; walk.Next(chunk);) {
            if (chunk.tag == SKELETON_FILE && chunk.data.size() >= 4) {
                facts.skeletonFile = Load<uint32_t>(chunk.data);
            }
        }
    }

    return true;
}

std::unique_ptr<ModelData> ReadModel(Bytes file, const ModelReadContext& context, ReadReport& report) {
    ModelReadNotes local;
    ModelReadNotes& notes = context.notes ? *context.notes : local;
    Source source;
    bool chunked = false;
    uint32_t version = 0;

    if (!FindVersion(file, report, source, chunked, version)) {
        return nullptr;
    }

    return ReadGuarded(report, "model", [&]() -> std::unique_ptr<ModelData> {
        if (version == STOCK_VERSION) {
            // A stock block inside a chunk is read as a stock file: what the chunks beside it say is not read.
            notes.stockBlocksInChunks += chunked;
            return ReadStockModel(source, context, notes);
        }

        return ReadNewerModel(file, source, chunked, context, notes);
    });
}

std::unique_ptr<ModelSkin> ReadModelSkin(Bytes skinFile, Bytes modelFile, const ModelData& model, ModelGeometrySink* sink, ReadReport& report, ModelReadNotes* notes) {
    ModelReadNotes local;
    SkinNeeds needs;

    if (!FindSkinNeeds(modelFile, report, needs)) {
        return nullptr;
    }

    const uint32_t version = Load<uint32_t>(needs.source.block, HEADER_VERSION);
    SkinLayout layout;
    layout.newer = IsNewer(version);
    layout.secondFlags = version >= LAST_MODERN_VERSION;
    return ReadGuarded(report, "skin", [&] { return ReadSkinFile(skinFile, needs, layout, model, sink, report, notes ? *notes : local); });
}

std::unique_ptr<ModelSequenceKeys> ReadModelSequenceKeys(Bytes file, const ModelData& model, uint32_t sequence, ReadReport& report, ModelReadNotes* notes) {
    return ReadGuarded(report, "keys", [&] { return ReadKeys(file, model.skeleton->sequences, model.lateKeys, model.tracks, sequence, report, notes); });
}

std::unique_ptr<ModelSequenceKeys> ReadSkeletonSequenceKeys(Bytes file, const SkeletonData& skeleton, uint32_t sequence, ReadReport& report, ModelReadNotes* notes) {
    return ReadGuarded(report, "keys", [&] { return ReadKeys(file, skeleton.sequences, skeleton.lateKeys, skeleton.tracks, sequence, report, notes); });
}

std::unique_ptr<BoneSetData> ReadBoneSet(Bytes file, ReadReport& report, ModelReadNotes* notes) {
    ModelReadNotes local;
    ModelReadNotes& all = notes ? *notes : local;

    if (file.size() < BONE_FILE_HEADER_SIZE || Load<uint32_t>(file) != 1) {
        report.Refuse("bone set: the file does not start with version 1");
        return nullptr;
    }

    Bytes bones;
    Bytes matrices;
    const bool walked = Formats::WalkCatalog(file, BONE_FILE_HEADER_SIZE, BONE_SET, nullptr, report, [&](const Formats::Chunk& chunk) {
        switch (chunk.tag) {
            case Formats::Tag("BIDA", Formats::TagOrder::AsRead): bones = chunk.data; break;
            case Formats::Tag("BOMT", Formats::TagOrder::AsRead): matrices = chunk.data; break;
            default:
                all.unknownChunks++;
                all.unknownChunk = chunk.tag;
                break;
        }

        return true;
    });

    if (!walked) {
        return nullptr;
    }

    constexpr size_t MATRIX_SIZE = 16 * sizeof(float);

    // A file cut after its version has neither: that is damage too, not a set that moves nothing.
    if (bones.size() < 2 || bones.size() / 2 != matrices.size() / MATRIX_SIZE) {
        report.Refuse("bone set: " + std::to_string(bones.size() / 2) + " bones and " + std::to_string(matrices.size() / MATRIX_SIZE) + " matrices");
        return nullptr;
    }

    for (size_t i = 0; i < bones.size() / 2; i++) {
        if (i && Load<uint16_t>(bones, 2 * i) <= Load<uint16_t>(bones, 2 * i - 2)) {
            report.Refuse("bone set: bone " + std::to_string(Load<uint16_t>(bones, 2 * i)) + " is named twice, or out of its order");
            return nullptr;
        }

        for (size_t place = 0; place < 16; place++) {
            const float value = Load<float>(matrices, i * MATRIX_SIZE + place * sizeof(float));

            if (!std::isfinite(value) || (place % 4 == 3 && value != (place == 15 ? 1.0f : 0.0f))) {
                report.Refuse("bone set: the matrix of bone " + std::to_string(Load<uint16_t>(bones, 2 * i)) + " is not one that moves, turns and scales");
                return nullptr;
            }
        }
    }

    return ReadGuarded(report, "bone set", [&] {
        Arena arena(bones.size() + matrices.size() + 64, MemoryCeiling(file.size()));
        auto set = std::make_unique<BoneSetData>();
        set->bones = arena.Copy<uint16_t>(bones, bones.size() / 2);
        set->matrices = arena.Copy<float>(matrices, matrices.size() / sizeof(float));
        set->block = arena.Finish();
        all.blockBytes += set->block.size;
        return set;
    });
}
