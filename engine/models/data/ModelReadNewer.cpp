#include "engine/models/data/ModelReadParts.h"

// The reader of the newer files of a model: versions 272 to 274, a model block among chunks that name the other
// files by number, and the skeleton of a file of its own.

namespace ModelReading {

namespace {

using namespace Formats::Models;
using Formats::Chunk;
using Formats::Tag;
using Formats::TagOrder;

constexpr uint32_t T(const char (&text)[5]) {
    return Tag(text, TagOrder::AsRead);
}

constexpr size_t SKELETON_PARENT_FILE = 8;

/// The chunks of a skeleton, as their data.
struct SkeletonChunks {
    Source attachments;
    Source bones;
    Source sequences;
    Bytes parent;
    Bytes keysFiles;
    Bytes boneSetFiles;
};

bool ReadSkeletonChunks(const SkeletonChunks& chunks, ModelReadNotes& notes, Arena& arena, SkeletonData& out) {
    SkeletonArrays arrays;
    arrays.loops = arrays.sequences = chunks.sequences;
    arrays.bones = chunks.bones;
    arrays.attachments = chunks.attachments;
    arrays.newerSequences = true;

    if (!chunks.sequences.block.empty()) {
        if (chunks.sequences.block.size() < 24) {
            return chunks.sequences.Refuse("sequences", "the chunk is shorter than its three arrays");
        }

        arrays.loopsAt = LoadArray(chunks.sequences.block, 0);
        arrays.sequencesAt = LoadArray(chunks.sequences.block, 8);
        arrays.sequenceLookupAt = LoadArray(chunks.sequences.block, 16);
    }

    if (!chunks.bones.block.empty()) {
        if (chunks.bones.block.size() < 16) {
            return chunks.bones.Refuse("bones", "the chunk is shorter than its two arrays");
        }

        arrays.bonesAt = LoadArray(chunks.bones.block, 0);
        arrays.keyBonesAt = LoadArray(chunks.bones.block, 8);
    }

    if (!chunks.attachments.block.empty()) {
        if (chunks.attachments.block.size() < 16) {
            return chunks.attachments.Refuse("attachments", "the chunk is shorter than its two arrays");
        }

        arrays.attachmentsAt = LoadArray(chunks.attachments.block, 0);
        arrays.attachmentLookupAt = LoadArray(chunks.attachments.block, 8);
    }

    std::vector<PendingKeys> pending;

    if (!ReadSequences(arrays, arena, notes, out) || !ReadBonesAndAttachments(arrays, arena, notes, pending, true, out)) {
        return false;
    }

    out.lateKeys = FinishPending(arena, pending, out.sequences.size());
    out.keysInParts = true;
    out.parentFile = chunks.parent.size() >= SKELETON_PARENT_FILE + 4 ? Load<uint32_t>(chunks.parent, SKELETON_PARENT_FILE) : 0;
    const size_t files = chunks.keysFiles.size() / 8;
    const std::span<SkeletonData::KeysFile> keysFiles = arena.Make<SkeletonData::KeysFile>(files);

    for (size_t i = 0; i < files; i++) {
        keysFiles[i].id = Load<uint16_t>(chunks.keysFiles, i * 8);
        keysFiles[i].variation = Load<uint16_t>(chunks.keysFiles, i * 8 + 2);
        keysFiles[i].file = Load<uint32_t>(chunks.keysFiles, i * 8 + 4);
    }

    out.keysFiles = keysFiles;
    out.boneSetFiles = arena.Copy<uint32_t>(chunks.boneSetFiles, chunks.boneSetFiles.size() / 4);
    return true;
}

} // namespace

std::unique_ptr<ModelData> ReadNewerModel(Bytes file, const Source& source, bool chunked, const ModelReadContext& context, ModelReadNotes& notes) {
    BlockLayout layout;
    layout.newer = true;
    layout.version = Load<uint32_t>(source.block, HEADER_VERSION);
    layout.cameraSize = MODERN_CAMERA_SIZE;
    layout.emitterSize = MODERN_PARTICLE_SIZE;

    if (!chunked) {
        return ReadModelBlock(source, layout, nullptr, context, notes);
    }

    ModelChunks chunks;
    chunks.fileBytes = file.size();
    const bool walked = Formats::WalkCatalog(file, 0, MODEL, nullptr, *source.report, [&](const Chunk& chunk) {
        switch (chunk.tag) {
            case T("MD21"): break;
            case T("TXID"): chunks.textureFiles = chunk.data; break;
            case T("SFID"): chunks.skinFiles = chunk.data; break;
            case T("AFID"): chunks.keysFiles = chunk.data; break;
            case T("BFID"): chunks.boneSetFiles = chunk.data; break;
            case T("SKID"): chunks.skeletonFile = Load<uint32_t>(chunk.data); break;
            case T("PFID"): chunks.physicsFile = Load<uint32_t>(chunk.data); break;
            case T("GPID"): chunks.emitterGeometry = chunk.data; break;
            case T("RPID"): chunks.emitterRecursion = chunk.data; break;
            case T("EXPT"): chunks.emitterExtrasOld = chunk.data; break;
            case T("EXP2"):
                chunks.emitterExtras = chunk.data;
                chunks.emitterExtrasPlace = chunk.place;
                break;
            case T("TXAC"): chunks.materialExtras = chunk.data; break;
            case T("PGD1"):
                chunks.emitterGeosets = chunk.data;
                chunks.emitterGeosetsPlace = chunk.place;
                break;
            case T("LDV1"): chunks.level = chunk.data; break;
            case T("EDGF"): chunks.edgeFades = chunk.data; break;
            case T("DETL"): chunks.lightDetails = chunk.data; break;
            case T("TEXL"): chunks.texturedLights = chunk.data; break;
            case T("PFDC"): chunks.physics = chunk.data; break;
            case T("PCOL"): chunks.furnitureCollision = chunk.data; break;
            case T("DBOC"): chunks.depthFades = chunk.data; break;
            case T("DPIV"): chunks.dpiv = chunk.data; break;
            case T("NERF"): chunks.alphaByDistance = chunk.data; break;
            case T("WFV1"):
                chunks.waterfall = chunk.data;
                chunks.waterfallVersion = 1;
                break;
            case T("WFV2"):
                chunks.waterfall = chunk.data;
                chunks.waterfallVersion = 2;
                break;
            case T("WFV3"):
                chunks.waterfall = chunk.data;
                chunks.waterfallVersion = 3;
                break;
            case T("PSBC"):
                chunks.parentSequenceBounds = chunk.data;
                chunks.parentSequenceBoundsPlace = chunk.place;
                break;
            case T("PEDC"):
                chunks.parentEvents = chunk.data;
                chunks.parentEventsPlace = chunk.place;
                break;
            case T("PABC"):
                chunks.parentSequencesLeftOut = chunk.data;
                chunks.parentSequencesLeftOutPlace = chunk.place;
                break;
            case T("PADC"):
                chunks.parentTextureWeights = chunk.data;
                chunks.parentTextureWeightsPlace = chunk.place;
                break;
            case T("AFRA"): break;
            default:
                notes.unknownChunks++;
                notes.unknownChunk = chunk.tag;
                break;
        }

        return true;
    });

    if (!walked) {
        return nullptr;
    }

    return ReadModelBlock(source, layout, &chunks, context, notes);
}

} // namespace ModelReading

std::unique_ptr<SkeletonData> ReadSkeleton(Bytes file, ReadReport& report, ModelReadNotes* notes) {
    using namespace ModelReading;
    ModelReadNotes local;
    ModelReadNotes& all = notes ? *notes : local;
    SkeletonChunks chunks;
    bool header = false;
    const auto part = [&](const Chunk& chunk) {
        Source source;
        source.block = chunk.data;
        source.place = chunk.place;
        source.chunk = chunk.tag;
        source.format = "skeleton";
        source.report = &report;
        return source;
    };
    chunks.attachments = chunks.bones = chunks.sequences = part(Chunk());
    const bool walked = Formats::WalkCatalog(file, 0, SKELETON, nullptr, report, [&](const Chunk& chunk) {
        switch (chunk.tag) {
            case T("SKL1"): header = true; break;
            case T("SKA1"): chunks.attachments = part(chunk); break;
            case T("SKB1"): chunks.bones = part(chunk); break;
            case T("SKS1"): chunks.sequences = part(chunk); break;
            case T("SKPD"): chunks.parent = chunk.data; break;
            case T("AFID"): chunks.keysFiles = chunk.data; break;
            case T("BFID"): chunks.boneSetFiles = chunk.data; break;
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

    if (!header) {
        report.Refuse("skeleton: the file has no SKL1 chunk");
        return nullptr;
    }

    return ReadGuarded(report, "skeleton", [&]() -> std::unique_ptr<SkeletonData> {
        size_t capacity = file.size() * 3 / 2 + 4096;

        // The first size is a guess; the second is what the first read needed.
        for (uint32_t pass = 0; pass < 2; pass++) {
            Arena arena(capacity, MemoryCeiling(file.size()));
            ModelReadNotes attempt = all;
            auto skeleton = std::make_unique<SkeletonData>();

            if (!ReadSkeletonChunks(chunks, attempt, arena, *skeleton)) {
                return nullptr;
            }

            if (arena.Spilled()) {
                capacity = arena.Needed();
                all.blocksMadeTwice++;
                continue;
            }

            skeleton->block = arena.Finish();
            attempt.blocksMadeTwice = all.blocksMadeTwice;
            attempt.blockBytes += skeleton->block.size;
            all = attempt;
            return skeleton;
        }

        report.Refuse("skeleton: memory: the second read needed more than the first");
        return nullptr;
    });
}
