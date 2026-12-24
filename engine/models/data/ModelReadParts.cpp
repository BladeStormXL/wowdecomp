#include "engine/models/data/ModelReadParts.h"
#include <algorithm>
#include <cstdlib>
#include <malloc.h>

// See ModelReadParts.h.

void ModelBlock::Free::operator()(std::byte* bytes) const {
    free(bytes);
}

namespace ModelReading {

Arena::Arena(size_t capacity, size_t ceiling) : m_capacity(std::max<size_t>(std::min(capacity, ceiling), 64)), m_ceiling(std::max<size_t>(ceiling, 64)) {
    m_bytes = static_cast<std::byte*>(calloc(1, m_capacity));

    if (!m_bytes) {
        throw ArenaOut{ false };
    }
}

Arena::~Arena() {
    free(m_bytes);

    for (std::byte* piece : m_spill) {
        free(piece);
    }
}

void* Arena::Take(size_t size, size_t align) {
    const size_t at = (m_used + align - 1) & ~(align - 1);

    if (size > m_ceiling || at > m_ceiling - size) {
        throw ArenaOut{ true };
    }

    m_used = at + size;

    if (m_spill.empty() && m_used <= m_capacity) {
        return m_bytes + at;
    }

    if (!size) {
        return m_bytes;
    }

    // Its place first: the list may have no memory left for one more. The memory of the C library is aligned for any
    // type of the readers.
    m_spill.push_back(nullptr);
    m_spill.back() = static_cast<std::byte*>(calloc(1, size));

    if (!m_spill.back()) {
        throw ArenaOut{ false };
    }

    return m_spill.back();
}

ModelBlock Arena::Finish() {
    ModelBlock block;
    const size_t used = std::max<size_t>(m_used, 1);
    // The block does not move: the spans point into it.
    block.size = used < m_capacity && _expand(m_bytes, used) ? used : m_capacity;
    block.bytes.reset(m_bytes);
    m_bytes = nullptr;
    return block;
}

bool Source::Refuse(std::string_view part, std::string_view why, uint64_t at) const {
    std::string text = format;
    text += ": ";
    text += part;
    text += ": ";
    text += why;
    return report->Refuse(std::move(text), at == ReadReport::NOWHERE ? ReadReport::NOWHERE : place + at, chunk);
}

bool CheckArray(const Source& source, ArrayRef array, size_t stride, std::string_view part) {
    if (array.count && !Fits(source.block.size(), array.offset, static_cast<uint64_t>(array.count) * stride)) {
        return source.Refuse(part, std::to_string(array.count) + " records of " + std::to_string(stride) + " bytes at " + std::to_string(array.offset) + " run past the end of a block of "
                                       + std::to_string(source.block.size()) + " bytes");
    }

    return true;
}

bool ReadWords(const Source& source, Arena& arena, ArrayRef array, std::string_view part, std::span<const uint16_t>& out) {
    if (!CheckArray(source, array, sizeof(uint16_t), part)) {
        return false;
    }

    out = arena.Copy<uint16_t>(source.block.subspan(array.count ? array.offset : 0), array.count);
    return true;
}

uint32_t Names::Add(std::string_view text) {
    if (text.empty()) {
        return 0;
    }

    if (text.size() >= m_ceiling || m_text.size() >= m_ceiling - text.size()) {
        throw ArenaOut{ true };
    }

    const uint32_t at = static_cast<uint32_t>(m_text.size());
    m_text.append(text);
    m_text.push_back('\0');
    return at;
}

std::span<const char> Names::Finish(Arena& arena) const {
    const std::span<char> out = arena.Make<char>(m_text.size());
    memcpy(out.data(), m_text.data(), m_text.size());
    return out;
}

bool ReadTrackHead(TrackContext& context, size_t at, bool hasValues, ModelKeyKind kind, uint16_t lastInterpolation, ModelTrackBase& out, RawTrack& raw, std::string_view part) {
    const Bytes block = context.source.block;
    out.interpolation = Load<uint16_t>(block, at);
    out.loop = Load<uint16_t>(block, at + 2);
    out.slot = hasValues ? context.counts->byKind[static_cast<size_t>(kind)]++ : context.counts->timeTracks++;
    raw.times = LoadArray(block, at + 4);

    if (hasValues) {
        raw.values = LoadArray(block, at + 12);
    }

    if (out.interpolation > lastInterpolation) {
        return context.source.Refuse(part, "a track has the interpolation " + std::to_string(out.interpolation) + ", and its values allow 0 to " + std::to_string(lastInterpolation), at);
    }

    if (out.loop != ModelTrackBase::NO_LOOP && out.loop >= context.loopCount) {
        return context.source.Refuse(part, "a track follows the loop " + std::to_string(out.loop) + " of " + std::to_string(context.loopCount), at);
    }

    if (!CheckArray(context.source, raw.times, 8, part) || !CheckArray(context.source, raw.values, 8, part)) {
        return false;
    }

    if (hasValues && raw.times.count != raw.values.count) {
        return context.source.Refuse(part, "a track has " + std::to_string(raw.times.count) + " lists of times and " + std::to_string(raw.values.count) + " lists of values", at);
    }

    raw.count = raw.times.count;

    if (out.loop != ModelTrackBase::NO_LOOP && raw.count > 1) {
        // The time of a loop reads the first list whatever the sequence is: the others are never played.
        context.notes->loopTracksSeveralLists++;
        raw.count = 1;
    }

    return true;
}

bool ReadTrackKeys(TrackContext& context, const RawTrack& raw, uint32_t index, size_t valueSize, ModelKeyKind kind, uint32_t slot, bool followsLoop, RawKeys& keys, std::string_view part) {
    const Bytes block = context.source.block;
    const ArrayRef times = LoadArray(block, raw.times.offset + static_cast<size_t>(index) * 8);
    const ArrayRef values = valueSize ? LoadArray(block, raw.values.offset + static_cast<size_t>(index) * 8) : ArrayRef();
    keys.timeCount = times.count;
    keys.timeOffset = times.offset;
    keys.valueCount = values.count;
    keys.valueOffset = values.offset;

    if (context.allHeld) {
        // A list is here when it fits here.
        keys.held = (!times.count || Fits(block.size(), times.offset, static_cast<uint64_t>(times.count) * 4))
            && (!values.count || Fits(block.size(), values.offset, static_cast<uint64_t>(values.count) * valueSize));
        context.notes->parentKeysPastChunk += !keys.held;
    } else if (followsLoop) {
        keys.held = true;
    } else if (index < context.sequences.size()) {
        keys.held = context.sequences[index].flags & ModelSequence::F_KEYS_HELD;
    } else {
        // No sequence can play the list.
        context.notes->tracksPastSequences++;
        return true;
    }

    if (!keys.held) {
        if (!context.allHeld && (times.count || values.count)) {
            ModelLateKeys late;
            late.part = context.part;
            late.kind = valueSize ? static_cast<uint8_t>(kind) : ModelLateKeys::TIMES_ALONE;
            late.slot = slot;
            late.timeCount = times.count;
            late.timeOffset = times.offset;
            late.valueCount = values.count;
            late.valueOffset = values.offset;
            context.pending->push_back({ index, late });
        }

        return true;
    }

    if (!CheckArray(context.source, times, 4, part) || (valueSize && !CheckArray(context.source, values, valueSize, part))) {
        return false;
    }

    if (valueSize && keys.timeCount != keys.valueCount) {
        // The key found by its time must have its value; a value alone is the value at any time.
        context.notes->keyCountsOff++;
        keys.timeCount = std::min(keys.timeCount, keys.valueCount);
    }

    for (uint32_t i = 1; i < keys.timeCount; i++) {
        if (Load<uint32_t>(block, keys.timeOffset + static_cast<size_t>(i) * 4) < Load<uint32_t>(block, keys.timeOffset + static_cast<size_t>(i - 1) * 4)) {
            context.notes->timesOutOfOrder++;
            break;
        }
    }

    return true;
}

bool ReadTimeTrack(TrackContext& context, size_t at, ModelTimeTrack& out, std::string_view part) {
    RawTrack raw;

    if (!ReadTrackHead(context, at, false, ModelKeyKind::Count, ModelTrackBase::LINEAR, out, raw, part)) {
        return false;
    }

    if (!raw.count) {
        return true;
    }

    const std::span<std::span<const uint32_t>> lists = context.arena->Make<std::span<const uint32_t>>(raw.count);

    for (uint32_t i = 0; i < raw.count; i++) {
        RawKeys keys;

        if (!ReadTrackKeys(context, raw, i, 0, ModelKeyKind::Count, out.slot, out.loop != ModelTrackBase::NO_LOOP, keys, part)) {
            return false;
        }

        if (keys.held) {
            lists[i] = context.arena->Copy<uint32_t>(context.source.block.subspan(keys.timeCount ? keys.timeOffset : 0), keys.timeCount);
        }
    }

    out.sequences = lists;
    return true;
}

bool CheckLifeTrack(TrackContext& context, size_t at, size_t valueSize, ArrayRef& times, ArrayRef& values, uint32_t& count, std::string_view part) {
    times = LoadArray(context.source.block, at);
    values = LoadArray(context.source.block, at + 8);

    if (!CheckArray(context.source, times, sizeof(ModelFixed16), part) || !CheckArray(context.source, values, valueSize, part)) {
        return false;
    }

    context.notes->keyCountsOff += times.count != values.count;
    count = std::min(times.count, values.count);
    return true;
}

static_assert(std::has_unique_object_representations_v<ModelLateKeys>, "copied whole into the block of an asset: no byte without a value");

std::span<const std::span<const ModelLateKeys>> FinishPending(Arena& arena, std::vector<PendingKeys>& pending, size_t sequenceCount) {
    if (pending.empty()) {
        return {};
    }

    std::stable_sort(pending.begin(), pending.end(), [](const PendingKeys& a, const PendingKeys& b) { return a.sequence < b.sequence; });
    const std::span<std::span<const ModelLateKeys>> out = arena.Make<std::span<const ModelLateKeys>>(sequenceCount);

    for (size_t first = 0; first < pending.size();) {
        size_t end = first;

        while (end < pending.size() && pending[end].sequence == pending[first].sequence) {
            end++;
        }

        const std::span<ModelLateKeys> lists = arena.Make<ModelLateKeys>(end - first);

        for (size_t i = first; i < end; i++) {
            lists[i - first] = pending[i].keys;
        }

        out[pending[first].sequence] = lists;
        first = end;
    }

    return out;
}

namespace {

constexpr size_t SEQUENCE_SIZE = 0x40;
constexpr size_t BONE_SIZE = 0x58;
constexpr size_t ATTACHMENT_SIZE = 0x28;

/// The sequences the game loops whatever their file says: standing, walking, running, swimming and their kin.
bool AlwaysLoops(uint16_t id) {
    switch (id) {
        case 0:
        case 4:
        case 5:
        case 13:
        case 41:
        case 42:
        case 43:
        case 44:
        case 45:
        case 69:
        case 119:
        case 120:
        case 143:
        case 223:
            return true;
        default:
            return false;
    }
}

/// Checks a list of numbers that each name one of `count` things, or nothing with 0xFFFF.
bool CheckLookup(const Source& source, std::span<const uint16_t> lookup, size_t count, std::string_view part) {
    for (size_t i = 0; i < lookup.size(); i++) {
        if (lookup[i] != 0xFFFF && lookup[i] >= count) {
            return source.Refuse(part, "entry " + std::to_string(i) + " names " + std::to_string(lookup[i]) + " of " + std::to_string(count));
        }
    }

    return true;
}

} // namespace

bool ReadSequences(const SkeletonArrays& arrays, Arena& arena, ModelReadNotes& notes, SkeletonData& out) {
    if (!CheckArray(arrays.loops, arrays.loopsAt, 4, "loops") || !CheckArray(arrays.sequences, arrays.sequencesAt, SEQUENCE_SIZE, "sequences")) {
        return false;
    }

    out.globalLoops = arena.Copy<uint32_t>(arrays.loops.block.subspan(arrays.loopsAt.count ? arrays.loopsAt.offset : 0), arrays.loopsAt.count);
    const uint32_t count = arrays.sequencesAt.count;
    const std::span<ModelSequence> sequences = arena.Make<ModelSequence>(count);
    const Bytes block = arrays.sequences.block;
    uint32_t blendKept = 0;
    uint32_t blendCopied = 0;

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = arrays.sequencesAt.offset + static_cast<size_t>(i) * SEQUENCE_SIZE;
        ModelSequence& sequence = sequences[i];
        sequence.id = Load<uint16_t>(block, at);
        sequence.variation = Load<uint16_t>(block, at + 2);
        sequence.duration = Load<uint32_t>(block, at + 4);
        sequence.moveSpeed = Load<float>(block, at + 8);
        sequence.flags = Load<uint32_t>(block, at + 0xC);
        sequence.frequency = Load<uint32_t>(block, at + 0x10);
        sequence.replayMin = Load<uint32_t>(block, at + 0x14);
        sequence.replayMax = Load<uint32_t>(block, at + 0x18);
        sequence.blendTimeIn = Load<uint16_t>(block, at + 0x1C);
        sequence.blendTimeOut = Load<uint16_t>(block, at + 0x1E);

        if (!arrays.newerSequences) {
            // One number of 32 bits for both. It is under 65,536 in every file read so far.
            if (sequence.blendTimeOut) {
                return arrays.sequences.Refuse("sequences", "sequence " + std::to_string(i) + " blends for longer than 65,535 ms", at + 0x1C);
            }

            sequence.blendTimeOut = sequence.blendTimeIn;
        } else if (!sequence.blendTimeOut) {
            // The flag says that the two are numbers of their own, and then a 0 is asked for.
            if (sequence.flags & ModelSequence::F_BLEND_TIMES_APART) {
                blendKept += sequence.blendTimeIn != 0;
            } else {
                blendCopied += sequence.blendTimeIn != 0;
                sequence.blendTimeOut = sequence.blendTimeIn;
            }
        }

        sequence.bounds.b = Load<C3Vector>(block, at + 0x20);
        sequence.bounds.t = Load<C3Vector>(block, at + 0x2C);
        sequence.radius = Load<float>(block, at + 0x38);
        sequence.variationNext = Load<uint16_t>(block, at + 0x3C);
        sequence.aliasNext = Load<uint16_t>(block, at + 0x3E);

        if (sequence.flags & ModelSequence::F_NOT_LOOPING) {
            sequence.flags |= ModelSequence::F_SECOND_NOT_LOOPING;
        }

        if (AlwaysLoops(sequence.id)) {
            sequence.flags &= ~uint32_t(ModelSequence::F_NOT_LOOPING);
        }
    }

    // The chains and the rings of the files are a few sequences long. Long ones on every sequence would cost the
    // square of their count.
    constexpr uint64_t WALK_BASE = 1 << 20;
    constexpr uint64_t WALK_TIMES = 64;
    const uint64_t longest = WALK_BASE + static_cast<uint64_t>(count) * WALK_TIMES;
    uint64_t walked = 0;
    const auto tooLong = [&] { return arrays.sequences.Refuse("sequences", "the aliases and the shared keys of the sequences form chains too long to follow"); };

    for (uint32_t i = 0; i < count; i++) {
        const ModelSequence& sequence = sequences[i];

        if (sequence.variationNext != 0xFFFF && sequence.variationNext >= count) {
            return arrays.sequences.Refuse("sequences", "sequence " + std::to_string(i) + " is followed by " + std::to_string(sequence.variationNext) + " of " + std::to_string(count));
        }

        // An alias leads to a sequence that is none.
        uint32_t steps = 0;

        for (uint32_t alias = i; sequences[alias].flags & ModelSequence::F_ALIAS; alias = sequences[alias].aliasNext) {
            if (sequences[alias].aliasNext >= count || ++steps > count) {
                return arrays.sequences.Refuse("sequences", "sequence " + std::to_string(i) + " is an alias that leads to no sequence");
            }
        }

        walked += steps;

        if (walked > longest) {
            return tooLong();
        }

        if (sequence.flags & ModelSequence::F_KEYS_HELD) {
            continue;
        }

        // The keys come from a file later: the game walks the sequences that share it, a ring that must close.
        steps = 0;

        for (uint32_t next = sequence.aliasNext; next != i; next = sequences[next].aliasNext) {
            if (next >= count || ++steps > count) {
                return arrays.sequences.Refuse("sequences", "the sequences that share the keys of sequence " + std::to_string(i) + " do not come back to it");
            }
        }

        walked += steps;

        if (walked > longest) {
            return tooLong();
        }
    }

    notes.blendOutFromIn += blendCopied;
    notes.blendOutZeroKept += blendKept;
    out.sequences = sequences;
    return ReadWords(arrays.sequences, arena, arrays.sequenceLookupAt, "sequence lookup", out.sequenceLookup) && CheckLookup(arrays.sequences, out.sequenceLookup, count, "sequence lookup");
}

bool ReadBonesAndAttachments(const SkeletonArrays& arrays, Arena& arena, ModelReadNotes& notes, std::vector<PendingKeys>& pending, bool partsApart, SkeletonData& out) {
    TrackContext context;
    context.arena = &arena;
    context.sequences = out.sequences;
    context.loopCount = static_cast<uint32_t>(out.globalLoops.size());
    context.counts = &out.tracks;
    context.notes = &notes;
    context.pending = &pending;

    if (!CheckArray(arrays.bones, arrays.bonesAt, BONE_SIZE, "bones") || !CheckArray(arrays.attachments, arrays.attachmentsAt, ATTACHMENT_SIZE, "attachments")) {
        return false;
    }

    const uint32_t count = arrays.bonesAt.count;
    const std::span<int32_t> keyBone = arena.Make<int32_t>(count);
    const std::span<uint32_t> flags = arena.Make<uint32_t>(count);
    const std::span<uint16_t> parent = arena.Make<uint16_t>(count);
    const std::span<uint16_t> distance = arena.Make<uint16_t>(count);
    const std::span<uint32_t> nameHash = arena.Make<uint32_t>(count);
    const std::span<C3Vector> pivot = arena.Make<C3Vector>(count);
    const std::span<ModelTrack<C3Vector>> translation = arena.Make<ModelTrack<C3Vector>>(count);
    const std::span<ModelTrack<ModelPackedQuaternion>> rotation = arena.Make<ModelTrack<ModelPackedQuaternion>>(count);
    const std::span<ModelTrack<C3Vector>> scale = arena.Make<ModelTrack<C3Vector>>(count);
    context.source = arrays.bones;
    context.part = partsApart ? ModelLateKeys::PART_BONES : ModelLateKeys::PART_MODEL;
    const Bytes block = arrays.bones.block;

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = arrays.bonesAt.offset + static_cast<size_t>(i) * BONE_SIZE;
        keyBone[i] = Load<int32_t>(block, at);
        flags[i] = Load<uint32_t>(block, at + 4);
        parent[i] = Load<uint16_t>(block, at + 8);
        distance[i] = Load<uint16_t>(block, at + 0xA);
        nameHash[i] = Load<uint32_t>(block, at + 0xC);
        pivot[i] = Load<C3Vector>(block, at + 0x4C);
        out.drivenBones = static_cast<uint16_t>(out.drivenBones + ((flags[i] & ModelBones::F_MOVES_WITHOUT_KEYS) != 0));

        // One pass in order builds the matrices: a parent comes before its bone.
        if (parent[i] != ModelBones::NO_PARENT && parent[i] >= i) {
            return arrays.bones.Refuse("bones", "bone " + std::to_string(i) + " has the parent " + std::to_string(parent[i]) + ", which does not come before it", at + 8);
        }

        if (!ReadTrack(context, at + 0x10, translation[i], "bones") || !ReadTrack(context, at + 0x24, rotation[i], "bones") || !ReadTrack(context, at + 0x38, scale[i], "bones")) {
            return false;
        }
    }

    out.bones.keyBone = keyBone;
    out.bones.flags = flags;
    out.bones.parent = parent;
    out.bones.distanceToParent = distance;
    out.bones.nameHash = nameHash;
    out.bones.pivot = pivot;
    out.bones.translation = translation;
    out.bones.rotation = rotation;
    out.bones.scale = scale;

    if (!ReadWords(arrays.bones, arena, arrays.keyBonesAt, "key bones", out.keyBones) || !CheckLookup(arrays.bones, out.keyBones, count, "key bones")) {
        return false;
    }

    const std::span<ModelAttachment> attachments = arena.Make<ModelAttachment>(arrays.attachmentsAt.count);
    context.source = arrays.attachments;
    context.part = partsApart ? ModelLateKeys::PART_ATTACHMENTS : ModelLateKeys::PART_MODEL;

    for (uint32_t i = 0; i < attachments.size(); i++) {
        const size_t at = arrays.attachmentsAt.offset + static_cast<size_t>(i) * ATTACHMENT_SIZE;
        ModelAttachment& attachment = attachments[i];
        attachment.id = Load<uint32_t>(arrays.attachments.block, at);
        attachment.bone = Load<uint16_t>(arrays.attachments.block, at + 4);
        attachment.unknown = Load<uint16_t>(arrays.attachments.block, at + 6);
        attachment.position = Load<C3Vector>(arrays.attachments.block, at + 8);

        if (attachment.bone >= count) {
            return arrays.attachments.Refuse("attachments", "attachment " + std::to_string(i) + " is on bone " + std::to_string(attachment.bone) + " of " + std::to_string(count), at + 4);
        }

        if (!ReadTrack(context, at + 0x14, attachment.visible, "attachments")) {
            return false;
        }
    }

    out.attachments = attachments;
    return ReadWords(arrays.attachments, arena, arrays.attachmentLookupAt, "attachment lookup", out.attachmentLookup)
        && CheckLookup(arrays.attachments, out.attachmentLookup, attachments.size(), "attachment lookup");
}

} // namespace ModelReading
