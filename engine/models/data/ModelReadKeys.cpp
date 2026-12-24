#include <algorithm>
#include "engine/models/data/ModelReadParts.h"

// The reader of the keys of one sequence that the file of a model, or of a skeleton, leaves to a file of their own.

namespace ModelReading {

namespace {

using namespace Formats::Models;
using Formats::Chunk;
using Formats::Tag;
using Formats::TagOrder;

constexpr size_t VALUE_SIZES[static_cast<size_t>(ModelKeyKind::Count) + 1] = {
    sizeof(C3Vector), sizeof(ModelPackedQuaternion), sizeof(C4Quaternion), sizeof(float), sizeof(ModelFixed16), sizeof(uint8_t), sizeof(uint16_t),
    sizeof(ModelSplineKey<C3Vector>), sizeof(ModelSplineKey<float>), 0,
};

/// Checks one list against the part of the file it is in, and cuts its times to its values.
bool CheckList(const Source parts[3], ModelLateKeys& list, ModelReadNotes& notes) {
    if (list.part >= ModelLateKeys::PART_COUNT || list.kind > ModelLateKeys::TIMES_ALONE) {
        return false;
    }

    const Source& source = parts[list.part];
    const size_t valueSize = VALUE_SIZES[list.kind];

    if (!CheckArray(source, { list.timeCount, list.timeOffset }, 4, "times") || !CheckArray(source, { list.valueCount, list.valueOffset }, std::max<size_t>(valueSize, 1), "values")) {
        return false;
    }

    if (valueSize && list.timeCount != list.valueCount) {
        notes.keyCountsOff++;
        list.timeCount = std::min(list.timeCount, list.valueCount);
    }

    for (uint32_t i = 1; i < list.timeCount; i++) {
        if (Load<uint32_t>(source.block, list.timeOffset + static_cast<size_t>(i) * 4) < Load<uint32_t>(source.block, list.timeOffset + static_cast<size_t>(i - 1) * 4)) {
            notes.timesOutOfOrder++;
            break;
        }
    }

    return true;
}

std::span<const uint32_t> CopyTimes(const Source parts[3], const ModelLateKeys& list, Arena& arena) {
    return arena.Copy<uint32_t>(parts[list.part].block.subspan(list.timeCount ? list.timeOffset : 0), list.timeCount);
}

template <class T>
void Fill(const Source parts[3], std::span<const ModelLateKeys> lists, const ModelTrackCounts& counts, Arena& arena, std::span<const ModelKeys<T>>& out) {
    const ModelKeyKind kind = ModelKeyKindOf<T>::KIND;
    const std::span<ModelKeys<T>> keys = arena.Make<ModelKeys<T>>(counts.byKind[static_cast<size_t>(kind)]);

    for (const ModelLateKeys& list : lists) {
        if (list.kind == static_cast<uint8_t>(kind) && list.slot < keys.size()) {
            keys[list.slot].times = CopyTimes(parts, list, arena);
            keys[list.slot].values = arena.Copy<T>(parts[list.part].block.subspan(list.valueCount ? list.valueOffset : 0), list.valueCount);
        }
    }

    out = keys;
}

} // namespace

std::unique_ptr<ModelSequenceKeys> ReadLateKeys(const Source parts[3], std::span<const ModelLateKeys> lists, const ModelTrackCounts& counts, uint32_t sequence, ModelReadNotes& notes) {
    std::vector<ModelLateKeys> checked(lists.begin(), lists.end());
    // The size of the block is known once the lists are checked: the lists of every track, then the keys.
    size_t capacity = counts.timeTracks * sizeof(std::span<const uint32_t>) + 256;

    for (const uint32_t count : counts.byKind) {
        capacity += count * sizeof(ModelKeys<float>) + 16;
    }

    const size_t fileBytes = parts[0].block.size() + parts[1].block.size() + parts[2].block.size();
    size_t keyBytes = 0;

    for (ModelLateKeys& list : checked) {
        if (!CheckList(parts, list, notes)) {
            if (!parts[0].report->Refused()) {
                parts[0].report->Refuse("keys: a list of keys of no known kind");
            }

            return nullptr;
        }

        const size_t bytes = static_cast<size_t>(list.timeCount) * 4 + static_cast<size_t>(list.valueCount) * VALUE_SIZES[list.kind];
        capacity += bytes + 32;
        keyBytes += bytes;

        // The lists may lie on one another: together they may not ask for much more than the file holds.
        if (keyBytes > MemoryCeiling(fileBytes)) {
            parts[0].report->Refuse("keys: memory: the lists ask for more than " + std::to_string(MEMORY_TIMES) + " times the size of the file");
            return nullptr;
        }
    }

    if (fileBytes) {
        notes.mostKeyBytesPerFileByte = std::max(notes.mostKeyBytesPerFileByte, static_cast<double>(keyBytes) / static_cast<double>(fileBytes));
    }

    Arena arena(capacity, capacity);
    auto keys = std::make_unique<ModelSequenceKeys>();
    keys->sequence = sequence;
    Fill(parts, checked, counts, arena, keys->vectors);
    Fill(parts, checked, counts, arena, keys->packedQuaternions);
    Fill(parts, checked, counts, arena, keys->quaternions);
    Fill(parts, checked, counts, arena, keys->floats);
    Fill(parts, checked, counts, arena, keys->fixed16s);
    Fill(parts, checked, counts, arena, keys->bytes);
    Fill(parts, checked, counts, arena, keys->words);
    Fill(parts, checked, counts, arena, keys->splineVectors);
    Fill(parts, checked, counts, arena, keys->splineFloats);
    const std::span<std::span<const uint32_t>> times = arena.Make<std::span<const uint32_t>>(counts.timeTracks);

    for (const ModelLateKeys& list : checked) {
        if (list.kind == ModelLateKeys::TIMES_ALONE && list.slot < times.size()) {
            times[list.slot] = CopyTimes(parts, list, arena);
        }
    }

    keys->times = times;

    if (arena.Spilled()) {
        parts[0].report->Refuse("keys: the lists need more memory than their counts say");
        return nullptr;
    }

    keys->block = arena.Finish();
    notes.blockBytes += keys->block.size;
    return keys;
}

bool FindKeysParts(Bytes file, ReadReport& report, ModelReadNotes& notes, Source parts[3]) {
    for (size_t i = 0; i < ModelLateKeys::PART_COUNT; i++) {
        parts[i] = Source();
        parts[i].format = "keys";
        parts[i].report = &report;
    }

    const uint32_t first = file.size() >= 4 ? Load<uint32_t>(file) : 0;

    if (!ANIMATION.Find(first)) {
        // The stock layout: the keys alone, without a chunk around them.
        parts[ModelLateKeys::PART_MODEL].block = file;
        return true;
    }

    return Formats::WalkCatalog(file, 0, ANIMATION, nullptr, report, [&](const Chunk& chunk) {
        size_t part = ModelLateKeys::PART_COUNT;

        switch (chunk.tag) {
            case Tag("AFM2", TagOrder::AsRead): part = ModelLateKeys::PART_MODEL; break;
            case Tag("AFSB", TagOrder::AsRead): part = ModelLateKeys::PART_BONES; break;
            case Tag("AFSA", TagOrder::AsRead): part = ModelLateKeys::PART_ATTACHMENTS; break;
            default:
                notes.unknownChunks++;
                notes.unknownChunk = chunk.tag;
                return true;
        }

        parts[part].block = chunk.data;
        parts[part].place = chunk.place;
        parts[part].chunk = chunk.tag;
        return true;
    });
}

} // namespace ModelReading
