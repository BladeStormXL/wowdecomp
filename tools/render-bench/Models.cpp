#include "tools/render-bench/Models.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/formats/names/FileNames.h"
#include "engine/models/M2Data.h"
#include "engine/models/data/ModelRead.h"
#include "tools/render-bench/ModelReference.h"
#include "tools/render-bench/ModelUse.h"
#include "tools/render-bench/Startup.h"

// See Models.h.

namespace {

double Seconds() {
    LARGE_INTEGER now;
    LARGE_INTEGER frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart);
}

struct File {
    std::vector<std::byte> bytes;

    Bytes All() const {
        return bytes;
    }
};

bool ReadFile(const std::string& name, File& out, std::string* why = nullptr) {
    SFileImpl* file = nullptr;

    if (name.empty() || !SFileOpenFile(name.c_str(), &file)) {
        if (why) {
            *why = name.empty() ? "no name" : "a list of an archive names it and no archive opens it (error " + std::to_string(GetLastError()) + ")";
        }

        return false;
    }

    out.bytes.resize(SFileGetFileSize(file, nullptr));
    const bool read = out.bytes.empty() || SFileReadFile(file, out.bytes.data(), static_cast<uint32_t>(out.bytes.size()), nullptr, nullptr, 0);

    if (!read && why) {
        *why = "it opens with " + std::to_string(out.bytes.size()) + " bytes and the read fails (error " + std::to_string(GetLastError()) + ")";
    }

    SFileCloseFile(file);
    return read;
}

/** Counts by a reason, with the first case of each. */
struct Reasons {
    std::map<std::string, std::pair<uint32_t, std::string>> byReason;

    void Add(const std::string& reason, const std::string& first) {
        auto& entry = byReason[reason];

        if (!entry.first++) {
            entry.second = first;
        }
    }

    void Print(const char* what) const {
        for (const auto& [reason, entry] : byReason) {
            printf("  %s: %s: %u, first %s\n", what, reason.c_str(), entry.first, entry.second.c_str());
        }
    }
};

std::string Lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char letter) { return static_cast<char>(tolower(letter)); });
    std::replace(out.begin(), out.end(), '/', '\\');
    return out;
}

unsigned long long U(uint64_t value) {
    return value;
}

/** The refusals of one kind of file: each with its reason, and how many share a reason once its numbers are left out. */
struct Refusals {
    std::vector<std::string> lines;
    std::map<std::string, std::pair<uint32_t, std::string>> byReason;
    uint32_t count = 0;

    void Add(const std::string& name, const ReadReport& report) {
        count++;

        if (lines.size() < 400) {
            lines.push_back(name + ": " + report.reason + (report.place != ReadReport::NOWHERE ? " (at byte " + std::to_string(report.place) + ")" : ""));
        }

        std::string reason;

        for (const char letter : report.reason) {
            if (!isdigit(static_cast<unsigned char>(letter))) {
                reason += letter;
            } else if (reason.empty() || reason.back() != '#') {
                reason += '#';
            }
        }

        auto& entry = byReason[reason];

        if (!entry.first++) {
            entry.second = name;
        }
    }

    void Print(const char* what) const {
        printf("%s refused: %u\n", what, count);

        for (const auto& [reason, entry] : byReason) {
            printf("  %u times: %s (first: %s)\n", entry.first, reason.c_str(), entry.second.c_str());
        }

        for (const std::string& line : lines) {
            printf("  refused %s\n", line.c_str());
        }
    }
};

/** What was read of one version of the files. */
struct Counts {
    uint32_t models = 0;
    uint32_t skins = 0;
    uint32_t skinsMissing = 0;
    uint32_t skinsWithoutName = 0;
    uint32_t keysFiles = 0;
    uint32_t keysRead = 0;
    uint32_t keysMissing = 0;
    uint32_t sequencesWithoutFile = 0;
    uint32_t sequences = 0;
    uint32_t sequencesLate = 0;
    uint64_t modelBytes = 0;
    uint64_t modelHeld = 0;
    uint64_t skinBytes = 0;
    uint64_t skinHeld = 0;
    uint64_t geometryBytes = 0;
    uint64_t keysBytes = 0;
    uint64_t keysHeld = 0;
    uint64_t vertices = 0;
    uint64_t sections = 0;
    uint64_t batches = 0;
    uint64_t bones = 0;
    uint32_t mostBones = 0;
    uint32_t over256Bones = 0;
    uint32_t sectionsPast65535 = 0;
    double modelSeconds = 0.0;
    double skinSeconds = 0.0;
    double keysSeconds = 0.0;
    double clientSeconds = 0.0;
    double longest = 0.0;
    std::string longestName;
    uint64_t largestHeld = 0;
    std::string largestName;
    /// The most a model holds for a byte of its file, and the most it holds past the size of its file.
    double mostHeldPerByte = 0.0;
    std::string mostHeldPerByteName;
    uint64_t mostHeldPastFile = 0;
    std::string mostHeldPastFileName;
    /// Sections whose bone was looked up again in the bytes of the two files, and those where the skin differs.
    uint64_t sectionBonesChecked = 0;
    uint64_t sectionBonesWrong = 0;
    std::string sectionBoneWrongFirst;
    /// The models with a skin that names, without a weight, a bone that is none of theirs.
    std::set<std::string> idleBonesModels;
    Reasons withoutFile;
    Reasons withoutName;
    ModelReadNotes notes;
    Refusals refusedModels;
    Refusals refusedSkins;
    Refusals refusedKeys;

    void Print(const char* kind) const {
        printf("%s models: %u read, %u refused; %llu bones, most %u, %u models over 256 bones; %llu vertices\n", kind, models, refusedModels.count, U(bones), mostBones, over256Bones, U(vertices));
        printf("%s skins: %u read, %u refused, %u not in the archives, %u without a name; %llu sections, %u past index 65,535, %llu batches\n", kind, skins, refusedSkins.count, skinsMissing,
            skinsWithoutName, U(sections), sectionsPast65535, U(batches));
        printf("%s sequences: %u, %u with their keys in a file of their own; files of keys: %u read %u times, %u refused, %u not in the archives; %u sequences without a file\n", kind, sequences,
            sequencesLate, keysFiles, keysRead, refusedKeys.count, keysMissing, sequencesWithoutFile);
        printf("%s bytes: models %llu in the files, %llu held; skins %llu in the files, %llu held and %llu handed over as geometry; keys %llu in the files, %llu held\n", kind, U(modelBytes),
            U(modelHeld), U(skinBytes), U(skinHeld), U(geometryBytes), U(keysBytes), U(keysHeld));
        printf("%s time: models %.2f s, skins %.2f s, keys %.2f s; the client's own reading of the models %.2f s; longest model %.2f ms (%s); largest held %llu bytes (%s)\n", kind, modelSeconds,
            skinSeconds, keysSeconds, clientSeconds, longest * 1000.0, longestName.c_str(), U(largestHeld), largestName.c_str());
        printf("%s notes: %u files named by a number without a name; %u lists of keys past the sequences; %u lists whose counts of times and values differ; %u lists whose times do not go up; "
               "%u tracks that follow a loop with several lists\n", kind, notes.filesWithoutName, notes.tracksPastSequences, notes.keyCountsOff, notes.timesOutOfOrder, notes.loopTracksSeveralLists);
        printf("%s memory: the most a model holds for a byte of its file: %.2f (%s); the most it holds past the size of its file: %llu bytes (%s); the most bytes of keys for a byte of their file: %.2f\n",
            kind, mostHeldPerByte, mostHeldPerByteName.c_str(), U(mostHeldPastFile), mostHeldPastFileName.c_str(), notes.mostKeyBytesPerFileByte);
        printf("%s sections: the bone of %llu sections looked up again in the bytes of the files, %llu not the one of the skin%s%s\n", kind, U(sectionBonesChecked), U(sectionBonesWrong),
            sectionBonesWrong ? ", first in " : "", sectionBoneWrongFirst.c_str());
        printf("%s notes: %u bones of vertices without a weight that are no bone of the model, read as 0, in %zu models%s%s\n", kind, notes.idleBonesPastEnd, idleBonesModels.size(), idleBonesModels.empty() ? "" : ", first ",
            idleBonesModels.empty() ? "" : idleBonesModels.begin()->c_str());
        withoutFile.Print("sequences without a file");
        withoutName.Print("skins without a name");
        printf("%s notes: batches: %u colours, %u transforms past the end, read as none; weights past the end, read as none: %u of a first texture, %u of a later one; %u textures past the end, kept; "
               "%u coordinates of a stock texture that are not those listed; %u stock batches with the number of an effect; %u coordinates left to the effect, %u of them listed all the same; %u batches over 4 textures, most %u\n", kind, notes.colorsPastEnd,
            notes.transformsPastEnd, notes.firstWeightsPastEnd, notes.laterWeightsPastEnd, notes.texturesPastEnd, notes.coordinatesOdd, notes.stockEffectsByNumber, notes.coordinatesByEffect, notes.newerCoordinatesListed,
            notes.batchesOverFourTextures, notes.mostTextures);
        printf("%s notes: %u centre bones past the end, read as 0; %u models whose coordinates name bones; %u batches with second flags left out; %u textures without a file number; "
               "%u emitters past the extras, %u past the older extras, %u past the geosets, %u past the models by number, %u past those they recurse to, %u materials or emitters past the material extras; %u stock blocks inside a chunk; %u lists of a parent's chunk that do not fit; "
               "%u ribbon transforms past the end; blend out of 0: %u take the blend in, %u kept at 0\n", kind, notes.centerBonesPastEnd, notes.transformsByBone, notes.secondFlagsLeftOut,
            notes.texturesWithoutNumber, notes.emitterExtrasShort, notes.emitterOldExtrasShort, notes.emitterGeosetsShort, notes.emitterGeometryShort, notes.emitterRecursionShort, notes.materialExtrasShort, notes.stockBlocksInChunks, notes.parentKeysPastChunk,
            notes.ribbonTransformsPastEnd, notes.blendOutFromIn, notes.blendOutZeroKept);
        printf("%s notes: %u bones of vertices past the list of their section; %u sections of a stock skin with a level; %u sections whose indices are not whole triangles; %u weighted bones that differ from the vertex's own; "
               "%u stock emitters marked for several textures; %u blocks made twice\n", kind, notes.bonesPastPalette, notes.stockSectionsWithLevel, notes.sectionsNotWholeTriangles, notes.vertexBonesDiffer, notes.stockEmittersSeveralTextures,
            notes.blocksMadeTwice);
        refusedModels.Print((std::string(kind) + " models").c_str());
        refusedSkins.Print((std::string(kind) + " skins").c_str());
        refusedKeys.Print((std::string(kind) + " files of keys").c_str());
    }
};

struct Skeleton {
    std::string name;
    File file;
    std::shared_ptr<const SkeletonData> data;
    std::shared_ptr<Skeleton> parent;
};

/** What a damaged copy is read with. */
struct Context {
    std::string name;
    File modelFile;
    std::unique_ptr<ModelData> model;
    std::shared_ptr<const SkeletonData> skeleton;
    std::shared_ptr<Skeleton> skeletonFile;
};

struct Sample {
    ModelSample::KIND kind;
    File file;
    std::shared_ptr<Context> context;
    uint32_t sequence = 0;
};

struct ChunkCounts {
    std::map<uint32_t, std::pair<uint32_t, uint64_t>> byTag;

    void Add(Bytes file, size_t start) {
        Formats::ChunkWalk walk(file, start);
        std::unordered_set<uint32_t> seen;

        for (Formats::Chunk chunk; walk.Next(chunk);) {
            auto& entry = byTag[chunk.tag];
            entry.first += seen.insert(chunk.tag).second;
            entry.second += chunk.data.size();
        }
    }

    void Print(const char* what, const Formats::ChunkCatalog& catalog) const {
        for (const auto& [tag, entry] : byTag) {
            printf("  %s chunk %s: %u files, %llu bytes%s\n", what, Formats::TagText(tag, Formats::TagOrder::AsRead).c_str(), entry.first, U(entry.second), catalog.Find(tag) ? "" : " (unknown)");
        }
    }
};

std::vector<uint32_t> Ring(std::span<const ModelSequence> sequences, uint32_t first) {
    std::vector<uint32_t> ring{ first };

    for (uint32_t next = sequences[first].aliasNext; next != first && next < sequences.size() && ring.size() <= sequences.size(); next = sequences[next].aliasNext) {
        ring.push_back(next);
    }

    return ring;
}

uint32_t KeysFileOf(std::span<const SkeletonData::KeysFile> files, const ModelSequence& sequence) {
    for (const SkeletonData::KeysFile& file : files) {
        if (file.id == sequence.id && file.variation == sequence.variation) {
            return file.file;
        }
    }

    return 0;
}

/// The list the files of the keys of a skeleton of its own file are looked for in: its own, or that of its parent.
std::span<const SkeletonData::KeysFile> KeysFilesOf(const Skeleton& skeleton) {
    const SkeletonData& data = *skeleton.data;
    return !data.keysFiles.empty() || !skeleton.parent || !skeleton.parent->data ? data.keysFiles : skeleton.parent->data->keysFiles;
}

/// The same for the tracks of a model: its own list, or that of its skeleton.
std::span<const SkeletonData::KeysFile> KeysFilesOf(const ModelData& model, const Skeleton* skeleton) {
    return !model.keysFiles.empty() || !skeleton ? model.keysFiles : KeysFilesOf(*skeleton);
}

/// Whether the keys of a sequence are in a file of their own, and no other sequence stands for it.
bool HasKeysFile(const ModelSequence& sequence) {
    return !(sequence.flags & (ModelSequence::F_KEYS_HELD | ModelSequence::F_ALIAS));
}

/// The name of the file of the keys of a sequence, for a model whose files are named after it.
std::string KeysNameAfter(const std::string& base, const ModelSequence& sequence) {
    char suffix[32];
    snprintf(suffix, sizeof(suffix), "%04d-%02d.anim", sequence.id, sequence.variation);
    return base + suffix;
}

/** What the reads of a model and of the files beside it gave: the blocks of the assets, what lies beside them, and the geometry. */
struct ReadResult {
    std::vector<ModelBlock> blocks;
    std::vector<uint64_t> numbers;
    std::vector<ModelVertex> vertices;
    std::vector<uint16_t> indices;

    /// An asset, null for a refused one: what it holds outside its block, then the block, which leaves it. `holder`
    /// is the block its lists lie in when it is not its own: the skeleton of a model lies in the block of the model.
    template <class T>
    void Add(const std::unique_ptr<T>& asset, const ModelBlock* holder = nullptr) {
        numbers.push_back(asset != nullptr);

        if (asset) {
            this->PutMembers(*asset, holder ? *holder : asset->block);
            blocks.push_back(std::move(asset->block));
        }
    }

    /// The members of an asset, then its block when it has one of its own.
    template <class T>
    static void AddTo(ModelDigest& digest, const T& asset, const ModelBlock* holder = nullptr) {
        ReadResult result;
        result.PutMembers(asset, holder ? *holder : asset.block);
        digest.Add(std::as_bytes(std::span(result.numbers)));

        if (!holder) {
            digest.Add(Bytes(asset.block.bytes.get(), asset.block.size), std::bit_cast<uintptr_t>(asset.block.bytes.get()));
        }
    }

    static void AddTo(ModelDigest& digest, const ModelData& model) {
        AddTo<ModelData>(digest, model);

        if (model.ownSkeleton) {
            AddTo<SkeletonData>(digest, *model.ownSkeleton, &model.block);
        }
    }

    /// `inOneBlock`: see ModelSameBlock.
    bool Same(const ReadResult& other, std::string& why, std::string& inOneBlock) const {
        if (numbers != other.numbers || blocks.size() != other.blocks.size()) {
            const auto apart = std::ranges::mismatch(numbers, other.numbers);
            const auto text = [](const std::vector<uint64_t>& of, auto at) { return at == of.end() ? std::string("none") : std::to_string(*at); };
            why = "number " + std::to_string(apart.in1 - numbers.begin()) + " of those outside the blocks: " + text(numbers, apart.in1) + " and " + text(other.numbers, apart.in2);
            return false;
        }

        for (size_t i = 0; i < blocks.size(); i++) {
            const bool sure = inOneBlock.empty();

            if (!ModelSameBlock(blocks[i], other.blocks[i], why, inOneBlock)) {
                why = "block " + std::to_string(i) + ": " + why;
                return false;
            }

            if (sure && !inOneBlock.empty()) {
                inOneBlock += " in block " + std::to_string(i);
            }
        }

        why = "the geometry of the skin";
        return indices == other.indices && vertices.size() == other.vertices.size()
            && (vertices.empty() || !memcmp(vertices.data(), other.vertices.data(), vertices.size() * sizeof(ModelVertex)));
    }

    private:
    /// A list: how long it is, and how far from the start of the block it lies.
    template <class T>
    void Put(const ModelBlock& block, std::span<T> list) {
        numbers.push_back(list.size());

        if (!list.empty()) {
            this->PutPlace(block, list.data());
        }
    }

    void Put(const ModelBlock& block, const ModelExtras* extras) {
        numbers.push_back(extras != nullptr);

        if (extras) {
            this->PutPlace(block, extras);
        }
    }

    template <class T>
        requires std::is_arithmetic_v<T>
    void Put(const ModelBlock&, T value) {
        uint64_t bits = 0;
        memcpy(&bits, &value, sizeof(value));
        numbers.push_back(bits);
    }

    void Put(const ModelBlock&, const CAaBox& box) {
        for (const uint32_t word : std::bit_cast<std::array<uint32_t, sizeof(CAaBox) / sizeof(uint32_t)>>(box)) {
            numbers.push_back(word);
        }
    }

    void Put(const ModelBlock&, const ModelTrackCounts& counts) {
        const auto& [byKind, timeTracks] = counts;
        numbers.insert(numbers.end(), std::begin(byKind), std::end(byKind));
        numbers.push_back(timeTracks);
    }

    void Put(const ModelBlock& block, const ModelBones& bones) {
        const auto& [keyBone, flags, parent, distanceToParent, nameHash, pivot, translation, rotation, scale] = bones;
        this->PutAll(block, keyBone, flags, parent, distanceToParent, nameHash, pivot, translation, rotation, scale);
    }

    void PutPlace(const ModelBlock& block, const void* place) {
        numbers.push_back(std::bit_cast<uintptr_t>(place) - std::bit_cast<uintptr_t>(block.bytes.get()));
    }

    template <class... T>
    void PutAll(const ModelBlock& block, const T&... values) {
        (this->Put(block, values), ...);
    }

    // Each names every member, so that a new one does not compile until it is compared too.
    void PutMembers(const ModelData& model, const ModelBlock& block) {
        const auto& [own, names, name, flags, filesByNumber, skeleton, ownSkeleton, skeletonFile, textures, textureReplacements, materials, materialExtras, colors, textureWeights, textureTransforms,
            textureCombiners, events, lights, cameras, cameraLookup, ribbons, emitters, collisionIndices, collisionPositions, collisionNormals, bounds, radius, collisionBounds, collisionRadius, skinCount,
            skinFiles, keysFiles, boneSetFiles, extras, tracks, lateKeys, vertexCount] = model;
        this->PutAll(block, names, name, flags, filesByNumber, skeleton == ownSkeleton.get(), skeletonFile, textures, textureReplacements, materials, materialExtras, colors, textureWeights,
            textureTransforms, textureCombiners, events, lights, cameras, cameraLookup, ribbons, emitters, collisionIndices, collisionPositions, collisionNormals, bounds, radius, collisionBounds,
            collisionRadius, skinCount, skinFiles, keysFiles, boneSetFiles, extras, tracks, lateKeys, vertexCount);
    }

    void PutMembers(const SkeletonData& skeleton, const ModelBlock& block) {
        const auto& [own, sequences, sequenceLookup, globalLoops, bones, keyBones, attachments, attachmentLookup, keysFiles, boneSetFiles, parentFile, keysInParts, tracks, lateKeys, drivenBones] = skeleton;
        this->PutAll(block, sequences, sequenceLookup, globalLoops, bones, keyBones, attachments, attachmentLookup, keysFiles, boneSetFiles, parentFile, keysInParts, tracks, lateKeys, drivenBones);
    }

    void PutMembers(const ModelSkin& skin, const ModelBlock& block) {
        const auto& [own, sections, batches, stages, shadowBatches, vertexCount, indexCount, firstModelVertex, boneCountMax] = skin;
        this->PutAll(block, sections, batches, stages, shadowBatches, vertexCount, indexCount, firstModelVertex, boneCountMax);
    }

    void PutMembers(const ModelSequenceKeys& keys, const ModelBlock& block) {
        const auto& [own, sequence, vectors, packedQuaternions, quaternions, floats, fixed16s, bytes, words, splineVectors, splineFloats, times] = keys;
        this->PutAll(block, sequence, vectors, packedQuaternions, quaternions, floats, fixed16s, bytes, words, splineVectors, splineFloats, times);
    }
};

class Check {
    public:
    Check(uint32_t damagedSeconds, uint32_t kinds, const char* samplesFolder) : m_damagedSeconds(damagedSeconds), m_kinds(kinds), m_samplesFolder(samplesFolder ? samplesFolder : "") {}

    bool Run();

    private:
    void LoadNames();
    std::string NameOf(uint32_t id);
    std::shared_ptr<Skeleton> SkeletonOf(uint32_t id);
    void ReadSkeletonKeys(const std::shared_ptr<Skeleton>& entry);
    void WriteSamples() const;
    const File* KeysFile(const std::string& name, Counts& counts);
    void Stock(const std::string& name, File& file, uint32_t index);
    void Newer(const std::string& name, File& file, const ModelFileFacts& facts, uint32_t index);
    void Skin(const std::string& skinName, const std::shared_ptr<Context>& context, Counts& counts, bool compare, bool keep);
    void Keep(ModelSample::KIND kind, const File& file, const std::shared_ptr<Context>& context, uint32_t sequence = 0);
    void Count(const ModelData& model, uint64_t fileBytes, double seconds, const std::string& name, Counts& counts);
    void Damaged();
    void Others();
    void Threads();
    bool Unreadable(const std::string& name, File& file);
    void WriteDigest(const std::string& name, ModelDigest& digest);

    struct CloseFile {
        void operator()(FILE* file) const {
            fclose(file);
        }
    };

    /// A line for each model and each skeleton: what was read of it.
    std::unique_ptr<FILE, CloseFile> m_reads;
    /// Of the model, or of the skeleton, that is read now, with its skins and its keys.
    ModelDigest m_modelDigest;
    ModelDigest m_skeletonDigest;
    uint32_t m_damagedSeconds;
    uint32_t m_kinds;
    std::string m_samplesFolder;
    Formats::FileNames m_names;
    Counts m_stock;
    Counts m_newer;
    /// Skins that lie beside a newer model under its name and that its list does not name.
    Counts m_beside;
    std::unordered_set<std::string> m_skinNames;
    ModelDifferences m_differences;
    ModelReference m_reference;
    ModelRandom m_random;
    std::map<uint32_t, std::shared_ptr<Skeleton>> m_skeletons;
    std::map<std::string, File> m_keysFiles;
    std::unordered_set<std::string> m_reached;
    std::vector<Sample> m_samples;
    uint64_t m_sampleBytes = 0;
    ChunkCounts m_modelChunks;
    ChunkCounts m_skeletonChunks;
    ChunkCounts m_keysChunks;
    ChunkCounts m_boneSetChunks;
    Refusals m_refusedVersions;
    Refusals m_refusedSkeletons;
    Refusals m_refusedBoneSets;
    std::map<uint32_t, uint32_t> m_versions;
    uint32_t m_faults = 0;
    uint32_t m_skinOutcomes = 0;
    uint32_t m_skeletonKeysRead = 0;
    uint32_t m_skeletonKeysMissing = 0;
    uint32_t m_modelsWithSkeletonFile = 0;
    uint32_t m_boneSets = 0;
    uint32_t m_valuesModels = 0;
    uint32_t m_unreadable = 0;
    std::vector<std::string> m_unreadableNames;
    uint32_t m_modelsCompared = 0;
    uint32_t m_clientRefused = 0;
    uint32_t m_keysWithoutChunks = 0;
    // What a newer skin says of where its vertices are in the model.
    uint32_t m_lowerSkins = 0;
    uint32_t m_lowerSkinsFitFromStart = 0;
    uint32_t m_lowerSkinsFitFromZero = 0;

    /// What the edges that fade say.
    struct Fades {
        uint32_t models = 0;
        uint32_t records = 0;
        uint32_t cosinesWrong = 0;
        uint32_t materialsWrong = 0;
        /// The surface is gone at a smaller cosine than it is whole at, at a larger one, at the same.
        uint32_t order[3] = {};
        uint32_t unknownC = 0;
        uint32_t unknown10 = 0;
        float cosines[2] = { 2.0f, -2.0f };
        float powers[2] = { FLT_MAX, -FLT_MAX };
    } m_fades;
};

void Check::LoadNames() {
    for (const char* table : Formats::FileNames::TABLES) {
        for (const std::string& candidate : Formats::FileNames::Candidates(table)) {
            File file;

            if (!ReadFile(candidate, file)) {
                continue;
            }

            ReadReport report;
            report.file = candidate;

            if (!m_names.Add(std::move(file.bytes), table, report)) {
                printf("table of names refused: %s\n", report.Text().c_str());
            }

            break;
        }
    }

    printf("names of files by number: %zu\n", m_names.Count());
}

std::string Check::NameOf(uint32_t id) {
    return Lower(m_names.Find(id));
}

void Check::Keep(ModelSample::KIND kind, const File& file, const std::shared_ptr<Context>& context, uint32_t sequence) {
    // The small files are always kept, so that every kind has its copies once the large ones filled the room.
    if (!m_damagedSeconds || (m_sampleBytes + file.bytes.size() > 500ull * 1024 * 1024 && file.bytes.size() > 16u * 1024) || file.bytes.size() > 24u * 1024 * 1024) {
        return;
    }

    m_sampleBytes += file.bytes.size();
    m_samples.push_back({ kind, file, context, sequence });
}

void Check::Count(const ModelData& model, uint64_t fileBytes, double seconds, const std::string& name, Counts& counts) {
    const uint32_t bones = model.skeleton->bones.Count();
    counts.models++;
    counts.modelBytes += fileBytes;
    counts.modelHeld += model.block.size;
    counts.modelSeconds += seconds;
    counts.vertices += model.vertexCount;
    counts.bones += model.ownSkeleton ? bones : 0;
    counts.mostBones = std::max(counts.mostBones, bones);
    counts.over256Bones += bones > 256;
    counts.sequences += static_cast<uint32_t>(model.skeleton->sequences.size());

    if (seconds > counts.longest) {
        counts.longest = seconds;
        counts.longestName = name;
    }

    if (model.block.size > counts.largestHeld) {
        counts.largestHeld = model.block.size;
        counts.largestName = name;
    }

    const uint64_t held = model.block.size + (model.ownSkeleton ? model.ownSkeleton->block.size : 0);

    if (fileBytes && static_cast<double>(held) / static_cast<double>(fileBytes) > counts.mostHeldPerByte) {
        counts.mostHeldPerByte = static_cast<double>(held) / static_cast<double>(fileBytes);
        counts.mostHeldPerByteName = name;
    }

    if (held > fileBytes && held - fileBytes > counts.mostHeldPastFile) {
        counts.mostHeldPastFile = held - fileBytes;
        counts.mostHeldPastFileName = name;
    }
}

bool Check::Unreadable(const std::string& name, File& file) {
    std::string why;

    if (ReadFile(name, file, &why)) {
        return false;
    }

    m_unreadable++;
    m_unreadableNames.push_back(name + ": " + why);
    return true;
}

const File* Check::KeysFile(const std::string& name, Counts& counts) {
    const auto found = m_keysFiles.find(name);

    if (found != m_keysFiles.end()) {
        return &found->second;
    }

    File file;

    if (!ReadFile(name, file)) {
        counts.keysMissing++;
        return nullptr;
    }

    m_reached.insert(name);
    counts.keysFiles++;
    counts.keysBytes += file.bytes.size();
    const uint32_t first = file.bytes.size() >= 4 ? Formats::Load<uint32_t>(file.All()) : 0;

    if (Formats::Models::ANIMATION.Find(first)) {
        m_keysChunks.Add(file.All(), 0);
    } else {
        m_keysWithoutChunks++;
    }

    return &m_keysFiles.emplace(name, std::move(file)).first->second;
}

void Check::WriteDigest(const std::string& name, ModelDigest& digest) {
    if (m_reads) {
        fprintf(m_reads.get(), "%s\t%016llx\n", name.c_str(), U(digest.Value()));
    }

    digest = ModelDigest();
}

void Check::Skin(const std::string& skinName, const std::shared_ptr<Context>& context, Counts& counts, bool compare, bool keep) {
    File file;

    if (!ReadFile(skinName, file)) {
        counts.skinsMissing++;
        return;
    }

    m_reached.insert(skinName);
    const ModelData& model = *context->model;
    ModelCheckSink sink;
    ReadReport report;
    report.file = skinName;
    const uint32_t idleBones = counts.notes.idleBonesPastEnd;
    const double start = Seconds();
    const std::unique_ptr<ModelSkin> skin = ReadModelSkin(file.All(), context->modelFile.All(), model, &sink, report, &counts.notes);
    counts.skinSeconds += Seconds() - start;

    if (counts.notes.idleBonesPastEnd != idleBones) {
        counts.idleBonesModels.insert(context->name);
    }

    const char* why = nullptr;
    const bool clientReads = compare && m_reference.LoadSkin(file.All(), why);

    if (model.filesByNumber && file.bytes.size() >= 0x30) {
        // Where the vertices of a lower level are: counted from the start the skin gives, or from the first vertex.
        const uint32_t first = Formats::Load<uint32_t>(file.All(), Formats::Models::SKIN_VERTEX_START);
        const uint32_t count = Formats::Load<uint32_t>(file.All(), 4);
        const uint32_t offset = Formats::Load<uint32_t>(file.All(), 8);

        if (first && count && Formats::Fits(file.bytes.size(), offset, static_cast<uint64_t>(count) * 2)) {
            uint32_t most = 0;
            uint32_t least = 0xFFFF;

            for (uint32_t i = 0; i < count; i++) {
                const uint16_t vertex = Formats::Load<uint16_t>(file.All(), offset + static_cast<size_t>(i) * 2);
                most = std::max<uint32_t>(most, vertex);
                least = std::min<uint32_t>(least, vertex);
            }

            m_lowerSkins++;
            m_lowerSkinsFitFromStart += static_cast<uint64_t>(first) + most < model.vertexCount;
            m_lowerSkinsFitFromZero += most < model.vertexCount && least >= (first & 0xFFFF);
        }
    }

    if (!skin) {
        counts.refusedSkins.Add(skinName, report);

        if (sink.asked && sink.dropped != 1) {
            printf("fault: a refused skin did not give back what it asked for: %s\n", skinName.c_str());
            m_faults++;
        }

        if (clientReads) {
            m_differences.Same(false, "a skin the client reads and the reader refuses");
            m_skinOutcomes++;
        }

        return;
    }

    // The bone of each section, looked up again in the bytes of the two files without the readers: the place the
    // skin gives, in the list of bones of the model.
    {
        Bytes block = context->modelFile.All();

        if (block.size() >= 8 && Formats::Load<uint32_t>(block) == Formats::Tag("MD21", Formats::TagOrder::AsRead)) {
            block = block.subspan(8);
        }

        const uint32_t comboCount = Formats::Load<uint32_t>(block, 0x78);
        const uint32_t comboOffset = Formats::Load<uint32_t>(block, 0x7C);
        const uint32_t sectionsOffset = Formats::Load<uint32_t>(file.All(), 0x20);

        for (size_t i = 0; i < skin->sections.size(); i++) {
            const size_t at = sectionsOffset + i * Formats::Models::SKIN_SECTION_SIZE;
            const uint16_t place = Formats::Load<uint16_t>(file.All(), at + 0xE);
            const uint16_t influences = Formats::Load<uint16_t>(file.All(), at + 0x10);
            const uint16_t expected = influences || place >= comboCount ? 0 : Formats::Load<uint16_t>(block, comboOffset + static_cast<size_t>(place) * 2);
            counts.sectionBonesChecked++;

            if (skin->sections[i].bone != expected) {
                if (!counts.sectionBonesWrong++) {
                    counts.sectionBoneWrongFirst = skinName + " section " + std::to_string(i) + ": bone " + std::to_string(skin->sections[i].bone) + ", the files say " + std::to_string(expected);
                }
            }
        }
    }

    counts.skins++;
    counts.skinBytes += file.bytes.size();
    counts.skinHeld += skin->block.size;
    counts.geometryBytes += sink.vertices.size() * sizeof(ModelVertex) + sink.indices.size() * sizeof(uint16_t);
    counts.sections += skin->sections.size();
    counts.batches += skin->batches.size();

    for (const ModelSection& section : skin->sections) {
        counts.sectionsPast65535 += section.firstIndex > 0xFFFF;
    }

    m_faults += !ModelUse(*skin, sink, model);
    ReadResult::AddTo(m_modelDigest, *skin);
    m_modelDigest.Add(std::as_bytes(std::span(sink.vertices)));
    m_modelDigest.Add(std::as_bytes(std::span(sink.indices)));

    if (compare) {
        if (clientReads) {
            m_reference.CompareSkin(*skin, sink.geometry, model, m_differences);
        } else {
            printf("the client refuses a skin the reader reads: %s: %s\n", skinName.c_str(), why ? why : "");
            m_differences.Same(false, "a skin the reader reads and the client refuses");
        }
    }

    if (keep) {
        this->Keep(ModelSample::SKIN, file, context);
        this->Keep(ModelSample::MODEL_UNDER_SKIN, file, context);
    }
}

void Check::Stock(const std::string& name, File& file, uint32_t index) {
    const std::string base = name.substr(0, name.size() - 3);
    auto context = std::make_shared<Context>();
    context->name = name;
    m_differences.file = &name;
    ReadReport report;
    report.file = name;
    ModelReadContext readContext;
    readContext.notes = &m_stock.notes;
    const double start = Seconds();
    context->model = ReadModel(file.All(), readContext, report);
    const double seconds = Seconds() - start;

    // The files of the keys of its sequences, for the room the client's reading needs after the model.
    std::vector<std::pair<uint32_t, const File*>> keys;
    size_t room = 0;

    if (context->model) {
        const std::span<const ModelSequence> sequences = context->model->skeleton->sequences;

        for (uint32_t i = 0; i < sequences.size(); i++) {
            if (!HasKeysFile(sequences[i])) {
                continue;
            }

            m_stock.sequencesLate++;

            if (const File* keysFile = this->KeysFile(KeysNameAfter(base, sequences[i]), m_stock)) {
                keys.push_back({ i, keysFile });
                room = std::max(room, keysFile->bytes.size());
            }
        }
    }

    const bool clientReads = m_reference.Load(file.All(), room);
    m_stock.clientSeconds += m_reference.seconds;

    if (!context->model) {
        m_stock.refusedModels.Add(name, report);

        if (clientReads) {
            m_differences.Same(false, "a model the client reads and the reader refuses");
        }

        m_keysFiles.clear();
        return;
    }

    const ModelData& model = *context->model;
    this->Count(model, file.bytes.size(), seconds, name, m_stock);
    m_faults += !ModelUse(model, m_random);
    ReadResult::AddTo(m_modelDigest, model);
    const bool values = index % 8 == 0;

    if (clientReads) {
        m_modelsCompared++;
        m_reference.Compare(model, m_differences);

        if (values) {
            m_valuesModels++;
            m_reference.CompareValues(model, -1, nullptr, nullptr, m_differences);
        }
    } else {
        m_clientRefused++;
        m_differences.Same(false, "a model the reader reads and the client refuses");
    }

    const bool keep = index % 23 == 0;
    context->modelFile = std::move(file);

    if (keep) {
        this->Keep(ModelSample::MODEL, context->modelFile, context);
    }

    for (uint32_t i = 0; i < model.skinCount; i++) {
        char suffix[16];
        snprintf(suffix, sizeof(suffix), "%02u.skin", i);
        this->Skin(base + suffix, context, m_stock, clientReads, keep);
    }

    for (const auto& [first, keysFile] : keys) {
        bool kept = false;

        for (const uint32_t sequence : Ring(model.skeleton->sequences, first)) {
            if (model.skeleton->sequences[sequence].flags & ModelSequence::F_KEYS_HELD) {
                m_differences.Explain("a sequence that shares the file of another and has its keys in the model: the client moves its lists again, the reader leaves them");
                continue;
            }

            ReadReport keysReport;
            keysReport.file = base + "(keys of sequence " + std::to_string(sequence) + ")";
            const double keysStart = Seconds();
            const std::unique_ptr<ModelSequenceKeys> modelKeys = ReadModelSequenceKeys(keysFile->All(), model, sequence, keysReport, &m_stock.notes);
            const std::unique_ptr<ModelSequenceKeys> skeletonKeys = modelKeys ? ReadSkeletonSequenceKeys(keysFile->All(), *model.skeleton, sequence, keysReport, &m_stock.notes) : nullptr;
            m_stock.keysSeconds += Seconds() - keysStart;

            if (!modelKeys || !skeletonKeys) {
                m_stock.refusedKeys.Add(keysReport.file, keysReport);
                continue;
            }

            m_stock.keysRead++;
            ReadResult::AddTo(m_modelDigest, *modelKeys);
            ReadResult::AddTo(m_modelDigest, *skeletonKeys);
            m_stock.keysHeld += modelKeys->block.size + skeletonKeys->block.size;
            m_faults += !ModelUse(*modelKeys, model.tracks) || !ModelUse(*skeletonKeys, model.skeleton->tracks);

            if (clientReads) {
                m_reference.CompareKeys(sequence, keysFile->All(), model, modelKeys.get(), skeletonKeys.get(), m_differences);

                if (values) {
                    m_reference.CompareValues(model, sequence, modelKeys.get(), skeletonKeys.get(), m_differences);
                }
            }

            if (keep && !kept) {
                kept = true;
                this->Keep(ModelSample::KEYS, *keysFile, context, sequence);
            }
        }
    }

    m_keysFiles.clear();
}

std::shared_ptr<Skeleton> Check::SkeletonOf(uint32_t id) {
    const auto found = m_skeletons.find(id);

    if (found != m_skeletons.end()) {
        return found->second;
    }

    auto skeleton = std::make_shared<Skeleton>();
    m_skeletons[id] = skeleton;
    skeleton->name = this->NameOf(id);

    if (!ReadFile(skeleton->name, skeleton->file)) {
        printf("skeleton %u (%s) is not in the archives\n", id, skeleton->name.c_str());
        return skeleton;
    }

    m_reached.insert(skeleton->name);
    m_skeletonChunks.Add(skeleton->file.All(), 0);
    ReadReport report;
    report.file = skeleton->name;
    const double start = Seconds();
    skeleton->data = ReadSkeleton(skeleton->file.All(), report, &m_newer.notes);
    const double seconds = Seconds() - start;

    if (!skeleton->data) {
        m_refusedSkeletons.Add(skeleton->name, report);
        return skeleton;
    }

    const SkeletonData& data = *skeleton->data;
    m_faults += !ModelUse(data, m_random);

    if (data.parentFile) {
        skeleton->parent = this->SkeletonOf(data.parentFile);
    }

    size_t late = 0;

    for (const auto& lists : data.lateKeys) {
        late += !lists.empty();
    }

    printf("skeleton %s: %zu bytes, %zu held, %.1f ms; %zu sequences, %zu with keys to read later, %u bones, %zu attachments, %zu files of keys, %zu sets of bones, parent %u\n", skeleton->name.c_str(),
        skeleton->file.bytes.size(), data.block.size, seconds * 1000.0, data.sequences.size(), late, data.bones.Count(), data.attachments.size(), data.keysFiles.size(), data.boneSetFiles.size(),
        data.parentFile);
    auto context = std::make_shared<Context>();
    context->name = skeleton->name;
    context->skeleton = skeleton->data;
    context->skeletonFile = skeleton;
    this->Keep(ModelSample::SKELETON, skeleton->file, context);
    ReadResult::AddTo(m_skeletonDigest, data);
    this->ReadSkeletonKeys(skeleton);
    this->WriteDigest(skeleton->name, m_skeletonDigest);
    return skeleton;
}

void Check::ReadSkeletonKeys(const std::shared_ptr<Skeleton>& entry) {
    Skeleton& skeleton = *entry;
    const SkeletonData& data = *skeleton.data;
    const std::span<const SkeletonData::KeysFile> files = KeysFilesOf(skeleton);
    auto context = std::make_shared<Context>();
    context->name = skeleton.name;
    context->skeleton = skeleton.data;
    context->skeletonFile = entry;
    uint32_t kept = 0;

    for (uint32_t i = 0; i < data.sequences.size(); i++) {
        if (!HasKeysFile(data.sequences[i])) {
            continue;
        }

        const uint32_t id = KeysFileOf(files, data.sequences[i]);
        const std::string name = id ? this->NameOf(id) : std::string();
        File file;

        if (!ReadFile(name, file)) {
            m_skeletonKeysMissing++;
            continue;
        }

        if (m_reached.insert(name).second) {
            m_newer.keysFiles++;
            m_newer.keysBytes += file.bytes.size();
            m_keysChunks.Add(file.All(), 0);
        }

        for (const uint32_t sequence : Ring(data.sequences, i)) {
            if (data.sequences[sequence].flags & ModelSequence::F_KEYS_HELD) {
                continue;
            }

            ReadReport report;
            report.file = name + " (sequence " + std::to_string(sequence) + " of " + skeleton.name + ")";
            const double start = Seconds();
            const std::unique_ptr<ModelSequenceKeys> keys = ReadSkeletonSequenceKeys(file.All(), data, sequence, report, &m_newer.notes);
            m_newer.keysSeconds += Seconds() - start;

            if (!keys) {
                m_newer.refusedKeys.Add(report.file, report);
                continue;
            }

            m_skeletonKeysRead++;
            ReadResult::AddTo(m_skeletonDigest, *keys);
            m_newer.keysHeld += keys->block.size;
            m_faults += !ModelUse(*keys, data.tracks);
        }

        if (kept++ < 3) {
            this->Keep(ModelSample::SKELETON_KEYS, file, context, i);
        }
    }
}

void Check::Newer(const std::string& name, File& file, const ModelFileFacts& facts, uint32_t index) {
    const std::string base = name.substr(0, name.size() - 3);
    auto context = std::make_shared<Context>();
    context->name = name;
    std::shared_ptr<Skeleton> skeleton;
    ReadReport report;
    report.file = name;

    if (facts.chunked) {
        m_modelChunks.Add(file.All(), 0);
    }

    if (facts.skeletonFile) {
        m_modelsWithSkeletonFile++;
        skeleton = this->SkeletonOf(facts.skeletonFile);

        if (!skeleton->data) {
            report.Refuse("model: its skeleton " + std::to_string(facts.skeletonFile) + " was not read");
            m_newer.refusedModels.Add(name, report);
            return;
        }

        context->skeleton = skeleton->data;
        context->skeletonFile = skeleton;
    }

    ModelReadContext readContext;
    readContext.names = &m_names;
    readContext.skeleton = context->skeleton.get();
    readContext.notes = &m_newer.notes;
    const double start = Seconds();
    context->model = ReadModel(file.All(), readContext, report);
    const double seconds = Seconds() - start;

    if (!context->model) {
        m_newer.refusedModels.Add(name, report);
        return;
    }

    const ModelData& model = *context->model;
    this->Count(model, file.bytes.size(), seconds, name, m_newer);
    m_faults += !ModelUse(model, m_random);
    ReadResult::AddTo(m_modelDigest, model);

    if (model.extras) {
        m_fades.models += !model.extras->edgeFades.empty();

        for (const ModelExtras::EdgeFade& fade : model.extras->edgeFades) {
            m_fades.records++;
            m_fades.cosinesWrong += !(fade.wholeCosine >= -1.0f && fade.wholeCosine <= 1.0f && fade.goneCosine >= -1.0f && fade.goneCosine <= 1.0f);
            m_fades.materialsWrong += fade.material >= model.materials.size();
            m_fades.order[fade.goneCosine < fade.wholeCosine ? 0 : fade.goneCosine > fade.wholeCosine ? 1 : 2]++;
            m_fades.unknownC += fade.unknownC != 0;
            m_fades.unknown10 += std::any_of(std::begin(fade.unknown10), std::end(fade.unknown10), [](uint8_t byte) { return byte != 0; });
            m_fades.cosines[0] = std::min({ m_fades.cosines[0], fade.wholeCosine, fade.goneCosine });
            m_fades.cosines[1] = std::max({ m_fades.cosines[1], fade.wholeCosine, fade.goneCosine });
            m_fades.powers[0] = std::min(m_fades.powers[0], fade.power);
            m_fades.powers[1] = std::max(m_fades.powers[1], fade.power);
        }
    }

    const bool keep = index % 23 == 0;
    context->modelFile = std::move(file);

    if (keep) {
        this->Keep(ModelSample::MODEL, context->modelFile, context);
    }

    if (model.skinFiles.empty()) {
        for (uint32_t i = 0; i < model.skinCount; i++) {
            char suffix[16];
            snprintf(suffix, sizeof(suffix), "%02u.skin", i);
            this->Skin(base + suffix, context, m_newer, false, keep);
        }
    }

    for (const uint32_t id : model.skinFiles) {
        const std::string skinName = this->NameOf(id);

        if (skinName.empty()) {
            m_newer.skinsWithoutName += id != 0;

            if (id) {
                m_newer.withoutName.Add("no table names the file " + std::to_string(id), name);
                printf("skin without a name: file %u of %s\n", id, name.c_str());
            }

            continue;
        }

        this->Skin(skinName, context, m_newer, false, keep);
    }

    for (uint32_t i = 0; i < 10; i++) {
        char suffix[16];
        snprintf(suffix, sizeof(suffix), "%02u.skin", i);
        const std::string beside = base + suffix;

        if (m_skinNames.count(beside) && !m_reached.count(beside)) {
            printf("skin beside a newer model that does not name it: %s\n", beside.c_str());
            this->Skin(beside, context, m_beside, false, false);
        }
    }

    // The keys of its own tracks: in the files its own list names, else in those of its skeleton.
    const SkeletonData& bones = *model.skeleton;
    const std::span<const SkeletonData::KeysFile> files = KeysFilesOf(model, skeleton.get());
    bool kept = false;

    for (uint32_t i = 0; i < bones.sequences.size(); i++) {
        if (!HasKeysFile(bones.sequences[i])) {
            continue;
        }

        m_newer.sequencesLate += model.ownSkeleton != nullptr;
        std::string keysName;

        if (files.empty() && !model.filesByNumber) {
            keysName = KeysNameAfter(base, bones.sequences[i]);
        } else if (const uint32_t id = KeysFileOf(files, bones.sequences[i])) {
            keysName = this->NameOf(id);
        }

        if (keysName.empty()) {
            m_newer.sequencesWithoutFile++;
            // Why, and whether a list of keys of the model or of its skeleton waits for the file.
            const bool waited = (i < model.lateKeys.size() && !model.lateKeys[i].empty()) || (i < bones.lateKeys.size() && !bones.lateKeys[i].empty());
            const uint32_t id = KeysFileOf(files, bones.sequences[i]);
            const std::string reason = std::string(id ? "its file has a number without a name" : files.empty() ? "the model lists no file of keys" : "the list of files has none for its id and variation")
                + (bones.sequences[i].duration ? "" : ", and it lasts 0 ms") + (waited ? ", and lists of keys wait for it" : ", and no list of keys waits for it");
            m_newer.withoutFile.Add(reason, name + " sequence " + std::to_string(i) + " (animation " + std::to_string(bones.sequences[i].id) + "-" + std::to_string(bones.sequences[i].variation) + ")");
            continue;
        }

        const File* keysFile = this->KeysFile(keysName, m_newer);

        if (!keysFile) {
            continue;
        }

        for (const uint32_t sequence : Ring(bones.sequences, i)) {
            if (bones.sequences[sequence].flags & ModelSequence::F_KEYS_HELD) {
                continue;
            }

            ReadReport keysReport;
            keysReport.file = keysName + " (sequence " + std::to_string(sequence) + " of " + name + ")";
            const double keysStart = Seconds();
            const std::unique_ptr<ModelSequenceKeys> modelKeys = ReadModelSequenceKeys(keysFile->All(), model, sequence, keysReport, &m_newer.notes);
            std::unique_ptr<ModelSequenceKeys> skeletonKeys;

            if (modelKeys && model.ownSkeleton) {
                skeletonKeys = ReadSkeletonSequenceKeys(keysFile->All(), bones, sequence, keysReport, &m_newer.notes);
            }

            m_newer.keysSeconds += Seconds() - keysStart;

            if (!modelKeys || (model.ownSkeleton && !skeletonKeys)) {
                m_newer.refusedKeys.Add(keysReport.file, keysReport);
                continue;
            }

            m_newer.keysRead++;
            ReadResult::AddTo(m_modelDigest, *modelKeys);

            if (skeletonKeys) {
                ReadResult::AddTo(m_modelDigest, *skeletonKeys);
            }

            m_newer.keysHeld += modelKeys->block.size + (skeletonKeys ? skeletonKeys->block.size : 0);
            m_faults += !ModelUse(*modelKeys, model.tracks) || (skeletonKeys && !ModelUse(*skeletonKeys, bones.tracks));

            if (keep && !kept) {
                kept = true;
                this->Keep(ModelSample::KEYS, *keysFile, context, sequence);
            }
        }
    }

    // The files of keys of a skeleton are read by many models: they stay. Those of one model go.
    if (!skeleton) {
        m_keysFiles.clear();
    }
}

void Check::Others() {
    std::vector<std::string> names;
    StartupListFiles(".bone", names);
    names.erase(std::unique(names.begin(), names.end()), names.end());

    for (const std::string& name : names) {
        File file;

        if (this->Unreadable(name, file)) {
            continue;
        }

        m_boneSetChunks.Add(file.All(), Formats::Models::BONE_FILE_HEADER_SIZE);
        ReadReport report;
        report.file = name;
        const std::unique_ptr<BoneSetData> set = ReadBoneSet(file.All(), report, &m_newer.notes);

        if (!set) {
            m_refusedBoneSets.Add(name, report);
            continue;
        }

        m_boneSets++;
        m_faults += !ModelUse(*set);

        if (m_boneSets % 16 == 0) {
            this->Keep(ModelSample::BONE_SET, file, nullptr);
        }
    }

    // The skeletons no model read names, and the files no model nor skeleton reached.
    names.clear();
    StartupListFiles(".skel", names);
    names.erase(std::unique(names.begin(), names.end()), names.end());
    uint32_t skeletonsApart = 0;

    for (const std::string& name : names) {
        if (m_reached.count(name)) {
            continue;
        }

        skeletonsApart++;
        File file;
        ReadReport report;
        report.file = name;

        if (this->Unreadable(name, file)) {
        } else if (const std::unique_ptr<SkeletonData> data = ReadSkeleton(file.All(), report, &m_newer.notes)) {
            m_faults += !ModelUse(*data, m_random);
        } else {
            m_refusedSkeletons.Add(name, report);
        }
    }

    printf("skeleton files: %zu in the archives, %zu read through a model, %u read alone\n", names.size(), m_skeletons.size(), skeletonsApart);

    for (const char* extension : { ".skin", ".anim" }) {
        names.clear();
        StartupListFiles(extension, names);
        names.erase(std::unique(names.begin(), names.end()), names.end());
        uint32_t apart = 0;
        std::string first;

        for (const std::string& name : names) {
            if (!m_reached.count(name) && !apart++) {
                first = name;
            }
        }

        if (apart <= 80) {
            for (const std::string& name : names) {
                if (!m_reached.count(name)) {
                    printf("  not named by a model read: %s\n", name.c_str());
                }
            }
        }

        printf("%s files: %zu in the archives, %u that no model read names%s%s\n", extension, names.size(), apart, apart ? ", first: " : "", first.c_str());
    }
}

void Check::Damaged() {
    if (!m_damagedSeconds || m_samples.empty()) {
        return;
    }

    uint64_t copies = 0;
    uint64_t accepted = 0;
    uint64_t byKind[ModelSample::KIND_COUNT] = {};
    uint64_t acceptedByKind[ModelSample::KIND_COUNT] = {};
    uint32_t faults = 0;
    ModelRandom random(0x9E3779B97F4A7C15ull);
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(m_damagedSeconds) * 1000;

    while (GetTickCount64() < end) {
        for (uint32_t i = 0; i < 32; i++) {
            const Sample& kept = m_samples[random.Below(m_samples.size())];
            const Context* context = kept.context.get();
            ModelSample sample;
            sample.kind = kept.kind;
            sample.file = kept.file.All();
            sample.sequence = kept.sequence;

            if (context) {
                sample.modelFile = context->modelFile.All();
                sample.model = context->model.get();
                sample.skeleton = context->skeleton.get();
                sample.names = sample.model && sample.model->filesByNumber ? &m_names : nullptr;
            }

            bool read = false;

            if (!ModelReadDamaged(sample, random, read)) {
                printf("  in a copy of a file of %s\n", context ? context->name.c_str() : "a set of bones");
                faults++;
            }

            copies++;
            accepted += read;
            byKind[kept.kind]++;
            acceptedByKind[kept.kind] += read;
        }
    }

    size_t samples[ModelSample::KIND_COUNT] = {};

    for (const Sample& sample : m_samples) {
        samples[sample.kind]++;
    }

    static const char* const KINDS[ModelSample::KIND_COUNT] = { "models", "skins", "skins under a damaged model", "keys of a model", "skeletons", "keys of a skeleton", "sets of bones" };
    printf("damaged copies: %llu read from %zu files in %u s, %llu accepted and used, %llu refused, %u faults\n", U(copies), m_samples.size(), m_damagedSeconds, U(accepted), U(copies - accepted), faults);

    for (uint32_t i = 0; i < ModelSample::KIND_COUNT; i++) {
        printf("  %s: %zu files, %llu copies, %llu accepted\n", KINDS[i], samples[i], U(byKind[i]), U(acceptedByKind[i]));
    }

    m_faults += faults;
}

/// Writes the files kept for the damaged copies, each with what it is read with, for a program that links the
/// readers alone: a kind, a sequence, whether the files are named by number, three sizes, then the file of the model,
/// the file of the skeleton and the file itself.
void Check::WriteSamples() const {
    CreateDirectoryA(m_samplesFolder.c_str(), nullptr);
    uint32_t number = 0;

    for (const Sample& sample : m_samples) {
        const Context* context = sample.context.get();
        const File empty;
        const File& model = context ? context->modelFile : empty;
        const File& skeleton = context && context->skeletonFile ? context->skeletonFile->file : empty;
        char name[32];
        snprintf(name, sizeof(name), "\\%05u.sample", number++);
        FILE* out = fopen((m_samplesFolder + name).c_str(), "wb");

        if (!out) {
            printf("could not write %s%s\n", m_samplesFolder.c_str(), name);
            return;
        }

        const uint32_t head[6] = { static_cast<uint32_t>(sample.kind), sample.sequence, context && context->model && context->model->filesByNumber ? 1u : 0u, static_cast<uint32_t>(model.bytes.size()),
                                   static_cast<uint32_t>(skeleton.bytes.size()), static_cast<uint32_t>(sample.file.bytes.size()) };
        fwrite(head, sizeof(head), 1, out);
        fwrite(model.bytes.data(), 1, model.bytes.size(), out);
        fwrite(skeleton.bytes.data(), 1, skeleton.bytes.size(), out);
        fwrite(sample.file.bytes.data(), 1, sample.file.bytes.size(), out);
        fclose(out);
    }

    printf("files kept for the damaged copies: %u written to %s\n", number, m_samplesFolder.c_str());
}

bool Check::Run() {
    m_faults += !ModelCrafted();
    this->LoadNames();
    std::vector<std::string> names;
    StartupListFiles(".skin", names);
    m_skinNames.insert(names.begin(), names.end());
    names.clear();
    StartupListFiles(".m2", names);
    names.erase(std::unique(names.begin(), names.end()), names.end());
    printf("files of models in the archives: %zu\n", names.size());
    uint32_t index = 0;
    m_reads.reset(fopen("model-reads.txt", "wb"));

    if (!m_reads) {
        printf("cannot write model-reads.txt\n");
        m_faults++;
    }

    for (const std::string& name : names) {
        File file;

        if (this->Unreadable(name, file)) {
            continue;
        }

        ModelFileFacts facts;
        ReadReport report;
        report.file = name;

        if (!ReadModelFacts(file.All(), facts, report)) {
            m_refusedVersions.Add(name, report);
            continue;
        }

        m_versions[facts.version]++;
        index++;

        if (facts.version == Formats::Models::STOCK_VERSION) {
            if (m_kinds & 1) {
                this->Stock(name, file, index);
                this->WriteDigest(name, m_modelDigest);
            }
        } else if (m_kinds & 2) {
            this->Newer(name, file, facts, index);
            this->WriteDigest(name, m_modelDigest);
        }
    }

    m_reads.reset();
    printf("models by version:");

    for (const auto& [version, count] : m_versions) {
        printf(" %u: %u;", version, count);
    }

    printf(" %u files that could not be read\n", m_unreadable);
    m_refusedVersions.Print("files that are no model of a version the client reads");

    if (m_kinds & 1) {
        m_stock.Print("stock");
        printf("stock models read by the client too and compared: %u, %u the client refuses; tracks read at several times in %u of them\n", m_modelsCompared, m_clientRefused, m_valuesModels);
        m_differences.Print();
    }

    if (m_kinds & 2) {
        m_newer.Print("newer");
        printf("newer models with their skeleton in a file of its own: %u; skeletons: %zu, %u refused; their files of keys: %u lists of a sequence read, %u sequences whose file is not in the archives\n",
            m_modelsWithSkeletonFile, m_skeletons.size(), m_refusedSkeletons.count, m_skeletonKeysRead, m_skeletonKeysMissing);
        m_refusedSkeletons.Print("skeletons");
        printf("files of keys without chunks: %u\n", m_keysWithoutChunks);
        printf("skins of a lower level (their vertices start inside the model): %u; %u fit the model counted from that start, %u counted from the first vertex\n", m_lowerSkins, m_lowerSkinsFitFromStart,
            m_lowerSkinsFitFromZero);
        printf("edges that fade: %u of %u models; cosines %g to %g, %u records outside of -1 to 1; %u materials that are not there; gone at a smaller cosine than whole %u, at a larger one %u, at the same %u; powers %g to %g; the two unknown fields hold something in %u and %u\n",
            m_fades.records, m_fades.models, m_fades.cosines[0], m_fades.cosines[1], m_fades.cosinesWrong, m_fades.materialsWrong, m_fades.order[0], m_fades.order[1], m_fades.order[2], m_fades.powers[0], m_fades.powers[1],
            m_fades.unknownC, m_fades.unknown10);
        this->Others();
        printf("sets of bones: %u read, %u refused\n", m_boneSets, m_refusedBoneSets.count);
        m_refusedBoneSets.Print("sets of bones");
        printf("skins beside a newer model that does not name them: %u read, %u refused\n", m_beside.skins, m_beside.refusedSkins.count);
        m_beside.refusedSkins.Print("skins beside a model");
        m_modelChunks.Print("model", Formats::Models::MODEL);
        m_skeletonChunks.Print("skeleton", Formats::Models::SKELETON);
        m_keysChunks.Print("keys", Formats::Models::ANIMATION);
        m_boneSetChunks.Print("set of bones", Formats::Models::BONE_SET);
    }

    const uint32_t unknown = m_stock.notes.unknownChunks + m_newer.notes.unknownChunks;
    for (const std::string& line : m_unreadableNames) {
        printf("  not read: %s\n", line.c_str());
    }

    printf("unknown chunks: %u\n", unknown);
    fflush(stdout);

    if (m_kinds & 8) {
        this->Threads();
    }

    this->Damaged();

    if (!m_samplesFolder.empty()) {
        this->WriteSamples();
    }

    printf("faults: %u\n", m_faults);
    fflush(stdout);
    return !unknown && !m_faults && m_differences.found.empty() && !m_stock.sectionBonesWrong && !m_newer.sectionBonesWrong;
}

void Check::Threads() {
    struct Keys {
        uint32_t sequence;
        File file;
    };
    struct Item {
        std::string name;
        File file;
        /// Its first skin; empty when the archives do not have it.
        File skin;
        std::shared_ptr<const SkeletonData> skeleton;
        /// Files of keys of its sequences: the first and the last there are.
        std::vector<Keys> keys;
        /// For the first model met with this skeleton of its own file: the file is read too, with files of its keys.
        std::shared_ptr<const Skeleton> skeletonFile;
        std::vector<Keys> skeletonKeys;
    };
    const auto read = [this](const Item& item) {
        ReadResult result;
        ModelReadNotes notes;
        ModelReadContext context;
        context.names = &m_names;
        context.skeleton = item.skeleton.get();
        context.notes = &notes;
        ReadReport report;
        const std::unique_ptr<ModelData> model = ReadModel(item.file.All(), context, report);

        if (!model) {
            result.Add(model);
            return result;
        }

        if (!item.skin.bytes.empty()) {
            ModelCheckSink sink;
            const std::unique_ptr<ModelSkin> skin = ReadModelSkin(item.skin.All(), item.file.All(), *model, &sink, report, &notes);
            result.Add(skin);
            result.vertices = std::move(sink.vertices);
            result.indices = std::move(sink.indices);
        }

        for (const Keys& keys : item.keys) {
            result.Add(ReadModelSequenceKeys(keys.file.All(), *model, keys.sequence, report, &notes));

            if (model->ownSkeleton) {
                result.Add(ReadSkeletonSequenceKeys(keys.file.All(), *model->skeleton, keys.sequence, report, &notes));
            }
        }

        if (item.skeletonFile) {
            const std::unique_ptr<SkeletonData> skeleton = ReadSkeleton(item.skeletonFile->file.All(), report, &notes);

            for (size_t i = 0; skeleton && i < item.skeletonKeys.size(); i++) {
                result.Add(ReadSkeletonSequenceKeys(item.skeletonKeys[i].file.All(), *skeleton, item.skeletonKeys[i].sequence, report, &notes));
            }

            result.Add(skeleton);
        }

        // The keys above were read with the blocks of these two.
        result.Add(model->ownSkeleton, &model->block);
        result.Add(model);
        result.numbers.push_back(notes.blockBytes);
        return result;
    };
    // Up to `most` files of keys of a list of sequences, from its two ends.
    const auto keepKeys = [](std::span<const ModelSequence> sequences, size_t most, const auto& nameOf, std::vector<Keys>& out) {
        std::vector<uint32_t> late;

        for (uint32_t i = 0; i < sequences.size(); i++) {
            if (HasKeysFile(sequences[i])) {
                late.push_back(i);
            }
        }

        for (size_t k = 0; k < late.size() && out.size() < most; k++) {
            const uint32_t sequence = k % 2 ? late[late.size() - 1 - k / 2] : late[k / 2];
            Keys keys{ sequence, {} };

            if (ReadFile(nameOf(sequences[sequence]), keys.file)) {
                out.push_back(std::move(keys));
            }
        }
    };
    std::vector<std::string> names;
    StartupListFiles(".m2", names);
    names.erase(std::unique(names.begin(), names.end()), names.end());
    std::unordered_set<uint32_t> skeletonsMet;
    uint64_t keysFiles = 0;
    uint64_t skeletons = 0;
    uint64_t skeletonKeysFiles = 0;
    const uint32_t threadCount = std::max<uint32_t>(std::thread::hardware_concurrency(), 2);
    uint64_t models = 0;
    uint64_t skins = 0;
    uint64_t reads = 0;
    uint64_t different = 0;
    std::string firstDifferent;
    /// Reads compared with a third one, because a word they share with the read alone looks like an address of it.
    uint64_t inDoubt = 0;
    std::string firstInDoubt;
    const double start = Seconds();
    double aloneSeconds = 0.0;
    double togetherSeconds = 0.0;

    for (size_t first = 0; first < names.size(); first += 512) {
        std::vector<Item> items;

        for (size_t i = first; i < std::min(names.size(), first + 512); i++) {
            Item item;
            item.name = names[i];
            ModelFileFacts facts;
            ReadReport report;

            if (!ReadFile(item.name, item.file) || !ReadModelFacts(item.file.All(), facts, report)) {
                continue;
            }

            std::shared_ptr<Skeleton> skeleton;

            if (facts.skeletonFile) {
                skeleton = this->SkeletonOf(facts.skeletonFile);
                item.skeleton = skeleton->data;

                if (!item.skeleton) {
                    continue;
                }

                if (skeletonsMet.insert(facts.skeletonFile).second) {
                    const std::span<const SkeletonData::KeysFile> files = KeysFilesOf(*skeleton);
                    item.skeletonFile = skeleton;
                    keepKeys(item.skeleton->sequences, 6, [&](const ModelSequence& sequence) { return this->NameOf(KeysFileOf(files, sequence)); }, item.skeletonKeys);
                }
            }

            const std::string base = item.name.substr(0, item.name.size() - 3);
            ModelReadContext context;
            context.skeleton = item.skeleton.get();
            const std::unique_ptr<ModelData> model = ReadModel(item.file.All(), context, report);

            if (model) {
                const std::span<const SkeletonData::KeysFile> files = KeysFilesOf(*model, skeleton.get());
                const bool after = files.empty() && !model->filesByNumber;
                ReadFile(!model->skinFiles.empty() ? this->NameOf(model->skinFiles[0]) : base + "00.skin", item.skin);
                keepKeys(model->skeleton->sequences, 2, [&](const ModelSequence& sequence) { return after ? KeysNameAfter(base, sequence) : this->NameOf(KeysFileOf(files, sequence)); }, item.keys);
            }

            skins += !item.skin.bytes.empty();
            keysFiles += item.keys.size();
            skeletons += item.skeletonFile != nullptr;
            skeletonKeysFiles += item.skeletonKeys.size();
            items.push_back(std::move(item));
        }

        const double aloneStart = Seconds();

        std::vector<ReadResult> alone;

        for (const Item& item : items) {
            alone.push_back(read(item));
        }

        aloneSeconds += Seconds() - aloneStart;
        // Every thread reads every model of the group, so that each file, each skeleton and the table of names are
        // read by all of them at once.
        std::atomic<uint64_t> wrong{ 0 };
        std::mutex firstLock;
        std::vector<std::thread> threads;
        const double togetherStart = Seconds();

        for (uint32_t t = 0; t < threadCount; t++) {
            threads.emplace_back([&, t] {
                for (size_t k = 0; k < items.size(); k++) {
                    const size_t i = (k + t * 7) % items.size();
                    const ReadResult mine = read(items[i]);
                    std::string why;
                    std::string inOneBlock;
                    bool same = mine.Same(alone[i], why, inOneBlock);

                    if (same && !inOneBlock.empty()) {
                        // Data that looks like an address, or an address of the read alone: a third read tells.
                        const ReadResult third = read(items[i]);
                        std::string ofThird;
                        same = mine.Same(third, why, ofThird);
                        why = inOneBlock + ", and against a third read: " + why;
                        const std::lock_guard lock(firstLock);
                        inDoubt++;

                        if (firstInDoubt.empty()) {
                            firstInDoubt = items[i].name + ": " + inOneBlock;
                        }
                    }

                    if (!same) {
                        wrong++;
                        const std::lock_guard lock(firstLock);

                        if (firstDifferent.empty()) {
                            firstDifferent = items[i].name + ": " + why;
                        }
                    }
                }
            });
        }

        for (std::thread& thread : threads) {
            thread.join();
        }

        togetherSeconds += Seconds() - togetherStart;
        models += items.size();
        reads += items.size() * threadCount;
        different += wrong;
    }

    printf("threads: with these models, %llu files of keys for their sequences, %llu skeletons of a file of their own, and %llu files of keys for those\n", U(keysFiles), U(skeletons), U(skeletonKeysFiles));
    printf("threads: %llu models and the first skin of %llu read alone, then by %u threads at once: %llu reads, %llu that do not give what the read alone gave%s%s; %.2f s alone, %.2f s together, %.1f s in all\n", U(models), U(skins),
        threadCount, U(reads), U(different), different ? ", first " : "", firstDifferent.c_str(), aloneSeconds, togetherSeconds, Seconds() - start);
    printf("threads: %llu reads compared with a third one%s%s\n", U(inDoubt), inDoubt ? ", first " : "", firstInDoubt.c_str());
    m_faults += different != 0;
    fflush(stdout);
}

} // namespace

bool ModelsCheck(uint32_t damagedSeconds, uint32_t kinds, const char* samplesFolder) {
    // The check is large: its tables are not on the stack.
    const std::unique_ptr<Check> check = std::make_unique<Check>(damagedSeconds, kinds, samplesFolder);
    return check->Run();
}
