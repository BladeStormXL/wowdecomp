#pragma once

#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/models/data/ModelRead.h"

/**
 * What the readers of the stock and of the newer files of a model share: the memory of an asset, the checked access
 * to an array of a block, and the records that both versions lay out the same way.
 */
using Formats::Bytes;
using Formats::ReadReport;

namespace ModelReading {

using Formats::Fits;
using Formats::Load;

/**
 * What an asset may take for a file of `fileBytes`. The lists of a file may lie on one another, so that a small file
 * could ask for any amount: past this the file is refused. Of the files of the game, the model that holds the most
 * for its size holds 1.5 times its file, a skeleton 1.24 times (nightbornemale.skel), and no file of keys gives more
 * bytes of keys than it has.
 */
inline constexpr size_t MEMORY_TIMES = 4;
inline constexpr size_t MEMORY_BASE = 64 * 1024;

inline size_t MemoryCeiling(size_t fileBytes) {
    return fileBytes * MEMORY_TIMES + MEMORY_BASE;
}

/** Thrown by an arena that may give no more, or that the system gave no memory. ReadGuarded makes a refusal of it. */
struct ArenaOut {
    bool overCeiling = false;
};

/**
 * The memory of one asset. It is one block whose size is first an estimate from the size of the file. When that was
 * too small the arena goes on in other pieces and counts what it needed: the reader then reads once more into a block
 * of that size, so that an asset is always one block. A block larger than needed is cut in place. It never gives
 * more than `ceiling` in all.
 */
class Arena {
    public:
    Arena(size_t capacity, size_t ceiling);
    ~Arena();
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    /// Zeroed memory for `count` values, default constructed when their type asks for it.
    template <class T>
    std::span<T> Make(size_t count) {
        static_assert(alignof(T) <= 16);
        T* const first = static_cast<T*>(this->Take(count * sizeof(T), alignof(T)));

        if constexpr (!std::is_trivially_default_constructible_v<T>) {
            for (size_t i = 0; i < count; i++) {
                new (first + i) T();
            }
        }

        return { first, count };
    }

    /// A copy of `count` values that lie at the start of `source`. The caller has checked that they fit.
    template <class T>
    std::span<const T> Copy(Bytes source, size_t count) {
        static_assert(std::is_trivially_copyable_v<T> && alignof(T) <= 16);
        void* const first = this->Take(count * sizeof(T), alignof(T));

        if (count) {
            memcpy(first, source.data(), count * sizeof(T));
        }

        return { static_cast<const T*>(first), count };
    }

    /// The first size was too small: what was made is whole, in several pieces, and Needed says the size to take.
    bool Spilled() const {
        return !m_spill.empty();
    }

    size_t Needed() const {
        return m_used;
    }

    size_t Ceiling() const {
        return m_ceiling;
    }

    /// The block, cut to what was used. Only for an arena that did not spill.
    ModelBlock Finish();

    private:
    void* Take(size_t size, size_t align);

    std::byte* m_bytes = nullptr;
    size_t m_capacity = 0;
    size_t m_ceiling = 0;
    size_t m_used = 0;
    std::vector<std::byte*> m_spill;
};

/// Runs a reader and turns an arena that gave out, or a list the system has no memory for, into a refusal.
template <class Read>
auto ReadGuarded(ReadReport& report, std::string_view format, Read&& read) -> decltype(read()) {
    try {
        return read();
    } catch (const ArenaOut& out) {
        report.Refuse(std::string(format) + (out.overCeiling ? ": memory: the file asks for more than " + std::to_string(MEMORY_TIMES) + " times its size" : ": memory: there is none left for it"));
    } catch (const std::bad_alloc&) {
        report.Refuse(std::string(format) + ": memory: there is none left for it");
    }

    return nullptr;
}

/** A block whose arrays are a count and an offset from its start: a model block, a skin, the data of a chunk. */
struct Source {
    Bytes block;
    /// Where the block starts in the file, and the chunk it is, 0 for none.
    uint64_t place = 0;
    uint32_t chunk = 0;
    /// The kind of file, for the reason of a refusal.
    const char* format = "model";
    ReadReport* report = nullptr;

    /// Refuses the file: the part and the reason in words, and the byte of the block where the fault is.
    bool Refuse(std::string_view part, std::string_view why, uint64_t at = ReadReport::NOWHERE) const;
};

struct ArrayRef {
    uint32_t count = 0;
    uint32_t offset = 0;
};

/// The count and the offset at `at`. The caller has checked that the eight bytes fit.
inline ArrayRef LoadArray(Bytes block, size_t at) {
    return { Load<uint32_t>(block, at), Load<uint32_t>(block, at + 4) };
}

/// Whether the records of an array lie inside the block; refuses the file when they do not. An empty array may
/// point anywhere: the files do.
bool CheckArray(const Source& source, ArrayRef array, size_t stride, std::string_view part);

/// A list of numbers of 16 bits of the block, copied.
bool ReadWords(const Source& source, Arena& arena, ArrayRef array, std::string_view part, std::span<const uint16_t>& out);

/** The texts an asset keeps: the names of its files. The first byte is a zero. */
class Names {
    public:
    /// The records of a file may all name the same long text: the names take no more than the arena may give.
    explicit Names(size_t ceiling) : m_text(1, '\0'), m_ceiling(ceiling) {}

    /// The offset of the text in the names; 0 for an empty text.
    uint32_t Add(std::string_view text);
    std::span<const char> Finish(Arena& arena) const;

    private:
    std::string m_text;
    size_t m_ceiling;
};

/** A list of keys that the file of the model does not hold: where it will be in the file of its sequence. */
struct PendingKeys {
    uint32_t sequence;
    ModelLateKeys keys;
};

/** What the reader of a track needs to know of the asset it reads. */
struct TrackContext {
    Source source;
    Arena* arena = nullptr;
    /// The sequences the tracks have a list of keys for: their flags say which lists the block holds.
    std::span<const ModelSequence> sequences;
    uint32_t loopCount = 0;
    ModelTrackCounts* counts = nullptr;
    ModelReadNotes* notes = nullptr;
    std::vector<PendingKeys>* pending = nullptr;
    /// The part of a file of keys the tracks read now will be in: ModelLateKeys::PART.
    uint8_t part = 0;
    /// Every list of keys is in the block, whatever the sequences say: the tracks of a chunk of its own.
    bool allHeld = false;
};

/** A track as the block has it: two arrays of arrays. */
struct RawTrack {
    ArrayRef times;
    ArrayRef values;
    /// How many lists the track has: the larger of the two counts.
    uint32_t count = 0;
};

/** One list of keys as the block has it, after the checks. */
struct RawKeys {
    bool held = false;
    uint32_t timeCount = 0;
    uint32_t timeOffset = 0;
    uint32_t valueCount = 0;
    uint32_t valueOffset = 0;
};

/// Reads the head of a track at `at`, and gives it its slot. `hasValues`: false for a track of times alone.
bool ReadTrackHead(TrackContext& context, size_t at, bool hasValues, ModelKeyKind kind, uint16_t lastInterpolation, ModelTrackBase& out, RawTrack& raw, std::string_view part);
/// Checks list `index` of a track. A list the block does not hold is noted for the file of its sequence.
bool ReadTrackKeys(TrackContext& context, const RawTrack& raw, uint32_t index, size_t valueSize, ModelKeyKind kind, uint32_t slot, bool followsLoop, RawKeys& keys, std::string_view part);

template <class T>
constexpr uint16_t LastInterpolation() {
    return ModelKeyKindOf<T>::KIND == ModelKeyKind::SplineVector || ModelKeyKindOf<T>::KIND == ModelKeyKind::SplineFloat ? ModelTrackBase::HERMITE : ModelTrackBase::LINEAR;
}

/** The size of a track in a record: the head, the times, and the values when it has some. */
inline constexpr size_t TRACK_SIZE = 0x14;
inline constexpr size_t TIME_TRACK_SIZE = 0x0C;
inline constexpr size_t LIFE_TRACK_SIZE = 0x10;

template <class T>
bool ReadTrack(TrackContext& context, size_t at, ModelTrack<T>& out, std::string_view part) {
    static_assert(std::is_trivially_copyable_v<T>);
    const ModelKeyKind kind = ModelKeyKindOf<T>::KIND;
    RawTrack raw;

    if (!ReadTrackHead(context, at, true, kind, LastInterpolation<T>(), out, raw, part)) {
        return false;
    }

    if (!raw.count) {
        return true;
    }

    const std::span<ModelKeys<T>> lists = context.arena->Make<ModelKeys<T>>(raw.count);

    for (uint32_t i = 0; i < raw.count; i++) {
        RawKeys keys;

        if (!ReadTrackKeys(context, raw, i, sizeof(T), kind, out.slot, out.loop != ModelTrackBase::NO_LOOP, keys, part)) {
            return false;
        }

        if (keys.held) {
            lists[i].times = context.arena->Copy<uint32_t>(context.source.block.subspan(keys.timeCount ? keys.timeOffset : 0), keys.timeCount);
            lists[i].values = context.arena->Copy<T>(context.source.block.subspan(keys.valueCount ? keys.valueOffset : 0), keys.valueCount);
        }
    }

    out.sequences = lists;
    return true;
}

bool ReadTimeTrack(TrackContext& context, size_t at, ModelTimeTrack& out, std::string_view part);

/// Checks the two arrays of a value over the life of a particle; `count` is what both have.
bool CheckLifeTrack(TrackContext& context, size_t at, size_t valueSize, ArrayRef& times, ArrayRef& values, uint32_t& count, std::string_view part);

template <class T>
bool ReadLifeTrack(TrackContext& context, size_t at, ModelLifeTrack<T>& out, std::string_view part) {
    static_assert(std::is_trivially_copyable_v<T>);
    ArrayRef times;
    ArrayRef values;
    uint32_t count = 0;

    if (!CheckLifeTrack(context, at, sizeof(T), times, values, count, part)) {
        return false;
    }

    out.times = context.arena->Copy<ModelFixed16>(context.source.block.subspan(count ? times.offset : 0), count);
    out.values = context.arena->Copy<T>(context.source.block.subspan(count ? values.offset : 0), count);
    return true;
}

/// Writes the lists of keys the block does not hold where the asset keeps them: one list for each sequence.
std::span<const std::span<const ModelLateKeys>> FinishPending(Arena& arena, std::vector<PendingKeys>& pending, size_t sequenceCount);

/** The arrays of a skeleton as a block has them: of the header of a model, or of the chunks of a skeleton file. */
struct SkeletonArrays {
    Source loops;
    ArrayRef loopsAt;
    Source sequences;
    ArrayRef sequencesAt;
    ArrayRef sequenceLookupAt;
    Source bones;
    ArrayRef bonesAt;
    ArrayRef keyBonesAt;
    Source attachments;
    ArrayRef attachmentsAt;
    ArrayRef attachmentLookupAt;
    /// The first versions that split the time of a blend in two.
    bool newerSequences = false;
};

/// Reads the sequences and the loops: what every track of the model needs first.
bool ReadSequences(const SkeletonArrays& arrays, Arena& arena, ModelReadNotes& notes, SkeletonData& out);
/// Reads the bones and the attachments, with their tracks.
bool ReadBonesAndAttachments(const SkeletonArrays& arrays, Arena& arena, ModelReadNotes& notes, std::vector<PendingKeys>& pending, bool partsApart, SkeletonData& out);

/** What differs between the versions of a model block. */
struct BlockLayout {
    bool newer = false;
    uint32_t version = 0;
    uint32_t cameraSize = Formats::Models::STOCK_CAMERA_SIZE;
    uint32_t emitterSize = Formats::Models::STOCK_PARTICLE_SIZE;
};

/** The chunks around the model block of a newer file, as their data; empty for those the file does not have. */
struct ModelChunks {
    /// The size of the whole file, for what the model may take.
    size_t fileBytes = 0;
    Bytes textureFiles;
    Bytes skinFiles;
    Bytes keysFiles;
    Bytes boneSetFiles;
    Bytes emitterGeometry;
    Bytes emitterRecursion;
    Bytes emitterExtrasOld;
    Bytes emitterExtras;
    uint64_t emitterExtrasPlace = 0;
    Bytes materialExtras;
    Bytes emitterGeosets;
    uint64_t emitterGeosetsPlace = 0;
    Bytes level;
    Bytes edgeFades;
    Bytes depthFades;
    Bytes lightDetails;
    Bytes texturedLights;
    Bytes physics;
    Bytes furnitureCollision;
    Bytes dpiv;
    Bytes waterfall;
    uint32_t waterfallVersion = 0;
    Bytes alphaByDistance;
    Bytes parentSequenceBounds;
    uint64_t parentSequenceBoundsPlace = 0;
    Bytes parentEvents;
    uint64_t parentEventsPlace = 0;
    Bytes parentSequencesLeftOut;
    uint64_t parentSequencesLeftOutPlace = 0;
    Bytes parentTextureWeights;
    uint64_t parentTextureWeightsPlace = 0;
    uint32_t physicsFile = 0;
    uint32_t skeletonFile = 0;
    bool any = false;
};

/**
 * Reads a model block into a model: the part both versions share, with the sizes of `layout` for the records that
 * changed. `chunks` is null for a file that is the block alone.
 */
std::unique_ptr<ModelData> ReadModelBlock(const Source& source, const BlockLayout& layout, const ModelChunks* chunks, const ModelReadContext& context, ModelReadNotes& notes);

/// The model block of the file of a model: the whole file, or the data of its MD21 chunk. False when there is none.
bool FindModelBlock(Bytes file, Source& source, bool& chunked);

/** The arrays of a model block a skin needs, checked again from the bytes of the file. */
struct SkinNeeds {
    Source source;
    ArrayRef vertices;
    ArrayRef boneCombos;
    ArrayRef textureCombos;
    ArrayRef coordCombos;
    ArrayRef weightCombos;
    ArrayRef transformCombos;
};

bool FindSkinNeeds(Bytes modelFile, ReadReport& report, SkinNeeds& needs);

/** What differs between a stock skin and a newer one. */
struct SkinLayout {
    bool newer = false;
    /// The second flags of a batch are flags, not a number of a geoset: version 274.
    bool secondFlags = false;
};

std::unique_ptr<ModelSkin> ReadSkinFile(Bytes skinFile, const SkinNeeds& needs, const SkinLayout& layout, const ModelData& model, ModelGeometrySink* sink, ReadReport& report, ModelReadNotes& notes);

/// Reads the lists of keys of one sequence from the parts of its file.
std::unique_ptr<ModelSequenceKeys> ReadLateKeys(const Source parts[3], std::span<const ModelLateKeys> lists, const ModelTrackCounts& counts, uint32_t sequence, ModelReadNotes& notes);

/// The parts of a file of keys: the whole file for one without chunks, else the data of its chunks.
bool FindKeysParts(Bytes file, ReadReport& report, ModelReadNotes& notes, Source parts[3]);

// The readers of each version, in their own files.
std::unique_ptr<ModelData> ReadStockModel(const Source& source, const ModelReadContext& context, ModelReadNotes& notes);
std::unique_ptr<ModelData> ReadNewerModel(Bytes file, const Source& source, bool chunked, const ModelReadContext& context, ModelReadNotes& notes);

} // namespace ModelReading
