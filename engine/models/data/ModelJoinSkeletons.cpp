#include <algorithm>
#include <iterator>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "engine/models/data/ModelReadParts.h"

// A skeleton and its parent as one: see JoinSkeletons in ModelRead.h.

namespace ModelReading {

namespace {

constexpr uint16_t NONE = SkeletonData::NONE;
constexpr size_t KINDS = static_cast<size_t>(ModelKeyKind::Count);

/** Makes the joined skeleton. The keys stay in the blocks of the two: only the lists of them are new. */
class Joiner {
    public:
    Joiner(const SkeletonData& own, const SkeletonData& parent, Arena& arena, SkeletonData& out) : m_own(own), m_parent(parent), m_arena(arena), m_out(out) {}

    /// False when there are more sequences than a number of 16 bits can name.
    bool Join();

    private:
    /// Finds the sequences that only the parent has.
    void Choose();
    void JoinSequences();
    void ChainVariations(std::span<ModelSequence> sequences);
    void JoinLookup();
    void JoinBones();
    void JoinAttachments();
    void JoinLateKeys();
    void JoinKeysFiles();
    /// What tells a sequence from the others: its animation and its variation.
    static uint32_t NameOf(uint16_t id, uint16_t variation) {
        return static_cast<uint32_t>(id) << 16 | variation;
    }
    template <class T>
    bool JoinTrack(const ModelTrack<T>& own, const ModelTrack<T>& parent, ModelTrack<T>& out);

    size_t OwnCount() const {
        return m_own.sequences.size();
    }

    size_t Count() const {
        return m_own.sequences.size() + m_added.size();
    }

    const SkeletonData& m_own;
    const SkeletonData& m_parent;
    Arena& m_arena;
    SkeletonData& m_out;

    /// The sequences of the parent that are added, in the order of its list.
    std::vector<uint16_t> m_added;
    /// By the place in the list of the parent: the place in the joined list, or NONE for one the skeleton has its own for.
    std::vector<uint16_t> m_places;
    /// By the place in m_added: the sequence of the skeleton itself an alias plays, or NONE.
    std::vector<uint16_t> m_played;
    /// By the number of a track of the parent among those of its kind: the number of the joined track that has its keys, or -1.
    std::vector<int64_t> m_slots[KINDS];
};

void Joiner::Choose() {
    std::unordered_map<uint32_t, uint16_t> own;
    const auto nameOf = [](const ModelSequence& sequence) { return NameOf(sequence.id, sequence.variation); };

    for (size_t i = 0; i < this->OwnCount(); i++) {
        own.emplace(nameOf(m_own.sequences[i]), static_cast<uint16_t>(i));
    }

    const std::span<const ModelSequence> sequences = m_parent.sequences;
    m_places.assign(sequences.size(), NONE);

    for (size_t i = 0; i < sequences.size(); i++) {
        if (own.contains(nameOf(sequences[i]))) {
            continue;
        }

        size_t end = i;

        while (sequences[end].flags & ModelSequence::F_ALIAS) {
            end = sequences[end].aliasNext;
        }

        const auto played = end != i ? own.find(nameOf(sequences[end])) : own.end();
        m_places[i] = static_cast<uint16_t>(this->Count());
        m_added.push_back(static_cast<uint16_t>(i));
        m_played.push_back(played != own.end() ? played->second : NONE);
    }
}

void Joiner::JoinSequences() {
    const std::span<ModelSequence> sequences = m_arena.Make<ModelSequence>(this->Count());
    std::ranges::copy(m_own.sequences, sequences.begin());

    for (size_t i = 0; i < m_added.size(); i++) {
        const ModelSequence& source = m_parent.sequences[m_added[i]];
        const uint16_t place = m_places[m_added[i]];
        ModelSequence& sequence = sequences[place];
        sequence = source;
        sequence.variationNext = NONE;

        if (m_played[i] != NONE) {
            // An alias of a sequence the skeleton has its own for plays that one, for as long as it lasts.
            ModelSequence& played = sequences[m_played[i]];
            sequence = played;
            sequence.id = source.id;
            sequence.variation = source.variation;
            sequence.frequency = source.frequency;
            sequence.variationNext = NONE;
            sequence.flags = (source.flags & ~uint32_t(ModelSequence::F_KEYS_HELD)) | (played.flags & ModelSequence::F_KEYS_HELD);
            sequence.aliasNext = m_played[i];

            if (!(played.flags & ModelSequence::F_KEYS_HELD)) {
                // It enters the ring of those that share the file.
                sequence.aliasNext = played.aliasNext;
                played.aliasNext = place;
            }
        } else if (!(source.flags & ModelSequence::F_KEYS_HELD) || (source.flags & ModelSequence::F_ALIAS)) {
            // The ring, or the chain to the sequence an alias plays, goes on without those that are not added.
            uint16_t next = source.aliasNext;

            while (m_places[next] == NONE || m_played[m_places[next] - this->OwnCount()] != NONE) {
                next = m_parent.sequences[next].aliasNext;
            }

            sequence.aliasNext = m_places[next];
        } else {
            sequence.aliasNext = place;
        }
    }

    this->ChainVariations(sequences);
    m_out.sequences = sequences;
    m_out.parentSequences = m_arena.Copy<uint16_t>(std::as_bytes(std::span(m_added)), m_added.size());
}

/// Variations of an animation the skeleton has come after its own. The chances of its own add up to all there is, so that
/// the parent's play when they are asked for by number.
void Joiner::ChainVariations(std::span<ModelSequence> sequences) {
    std::unordered_map<uint16_t, uint16_t> lasts;

    for (size_t i = this->OwnCount(); i < sequences.size(); i++) {
        const uint16_t id = sequences[i].id;
        const auto [last, isNew] = lasts.emplace(id, NONE);

        if (isNew) {
            last->second = m_own.FindSequence(id);

            for (size_t step = 0; last->second != NONE && sequences[last->second].variationNext != NONE; step++) {
                // A chain that comes back to its first has no end to go on from.
                last->second = step < this->OwnCount() ? sequences[last->second].variationNext : NONE;
            }
        }

        if (last->second != NONE) {
            sequences[last->second].variationNext = static_cast<uint16_t>(i);
        }

        last->second = static_cast<uint16_t>(i);
    }
}

void Joiner::JoinLookup() {
    std::vector<std::pair<uint16_t, uint16_t>> firsts;
    std::vector<bool> known(0x10000);

    for (size_t i = 0; i < this->Count(); i++) {
        const uint16_t id = m_out.sequences[i].id;

        if (!known[id]) {
            known[id] = true;
            const uint16_t own = m_own.FindSequence(id);
            firsts.emplace_back(id, own != NONE ? own : static_cast<uint16_t>(i));
        }
    }

    // The walk of SkeletonData::FindSequence, to the first free place. Some sizes leave an id without one: the next is tried.
    for (size_t size = firsts.size() * 3 / 2 | 1; size < firsts.size() * 4 && size < NONE; size += 2) {
        std::vector<uint16_t> places(size, NONE);

        const bool fits = std::ranges::all_of(firsts, [&](const auto& first) {
            size_t place = first.first % size;

            for (size_t step = 1; places[place] != NONE; step++) {
                if (step > size) {
                    return false;
                }

                place = (place + step * step) % size;
            }

            places[place] = first.second;
            return true;
        });

        if (fits) {
            m_out.sequenceLookup = m_arena.Copy<uint16_t>(std::as_bytes(std::span(places)), places.size());
            return;
        }
    }

    // Without a list the sequences are looked through one by one.
    m_out.sequenceLookup = {};
}

/**
 * Gives a track the lists of the sequences of the parent after its own. A track that follows a loop has one list for every
 * sequence: when either of the two does, the one of the skeleton stays as it is.
 *
 * A track has one interpolation: the keys of the parent are played with that of the skeleton when it has keys itself. The keys that
 * come later go to one bone alone: of several with one name, the last. The files of the game have no such pair, and no such bones.
 *
 * @return    whether the track has lists of the parent
 */
template <class T>
bool Joiner::JoinTrack(const ModelTrack<T>& own, const ModelTrack<T>& parent, ModelTrack<T>& out) {
    out = own;

    if (parent.loop != ModelTrackBase::NO_LOOP || (!own.sequences.empty() && own.loop != ModelTrackBase::NO_LOOP) || (own.sequences.empty() && parent.sequences.empty())) {
        return false;
    }

    // A track without a list for a sequence plays the first one.
    const auto listOf = [](const ModelTrack<T>& track, size_t sequence) {
        return track.sequences.empty() ? ModelKeys<T>() : track.sequences[sequence < track.sequences.size() ? sequence : 0];
    };
    const std::span<ModelKeys<T>> lists = m_arena.Make<ModelKeys<T>>(this->Count());

    for (size_t i = 0; i < this->OwnCount(); i++) {
        lists[i] = listOf(own, i);
    }

    for (size_t i = 0; i < m_added.size(); i++) {
        lists[this->OwnCount() + i] = m_played[i] != NONE ? listOf(own, m_played[i]) : listOf(parent, m_added[i]);
    }

    if (own.sequences.empty()) {
        out.interpolation = parent.interpolation;
        out.loop = ModelTrackBase::NO_LOOP;
    }

    out.sequences = lists;
    m_slots[static_cast<size_t>(ModelKeyKindOf<T>::KIND)][parent.slot] = own.slot;
    return !parent.sequences.empty();
}

void Joiner::JoinBones() {
    const ModelBones& own = m_own.bones;
    const ModelBones& parent = m_parent.bones;
    const uint32_t count = own.Count();
    std::unordered_map<uint32_t, uint32_t> names;

    for (uint32_t i = 0; i < parent.Count(); i++) {
        names.emplace(parent.nameHash[i], i);
    }

    const std::span<uint32_t> flags = m_arena.Make<uint32_t>(count);
    const std::span<ModelTrack<C3Vector>> translation = m_arena.Make<ModelTrack<C3Vector>>(count);
    const std::span<ModelTrack<ModelPackedQuaternion>> rotation = m_arena.Make<ModelTrack<ModelPackedQuaternion>>(count);
    const std::span<ModelTrack<C3Vector>> scale = m_arena.Make<ModelTrack<C3Vector>>(count);
    m_out.drivenBones = 0;

    for (uint32_t i = 0; i < count; i++) {
        flags[i] = own.flags[i];
        translation[i] = own.translation[i];
        rotation[i] = own.rotation[i];
        scale[i] = own.scale[i];

        if (const auto found = names.find(own.nameHash[i]); found != names.end()) {
            const uint32_t from = found->second;
            const bool moves = this->JoinTrack(own.translation[i], parent.translation[from], translation[i]);
            const bool turns = this->JoinTrack(own.rotation[i], parent.rotation[from], rotation[i]);
            const bool grows = this->JoinTrack(own.scale[i], parent.scale[from], scale[i]);

            if (moves || turns || grows) {
                // A bone without a key of its own does not say that it has some.
                flags[i] |= parent.flags[from] & ModelBones::F_TRANSFORMED;
            }
        }

        m_out.drivenBones = static_cast<uint16_t>(m_out.drivenBones + ((flags[i] & ModelBones::F_MOVES_WITHOUT_KEYS) != 0));
    }

    m_out.bones = own;
    m_out.bones.flags = flags;
    m_out.bones.translation = translation;
    m_out.bones.rotation = rotation;
    m_out.bones.scale = scale;
}

void Joiner::JoinAttachments() {
    const std::span<ModelAttachment> attachments = m_arena.Make<ModelAttachment>(m_own.attachments.size());
    const size_t count = m_parent.attachments.size();
    // Several may have one id: the first goes with the first. By id the first that is left, and after each the next with its id.
    std::unordered_map<uint32_t, size_t> firsts;
    std::vector<size_t> nexts(count, count);

    for (size_t i = count; i-- > 0;) {
        size_t& first = firsts.try_emplace(m_parent.attachments[i].id, count).first->second;
        nexts[i] = first;
        first = i;
    }

    for (size_t i = 0; i < attachments.size(); i++) {
        attachments[i] = m_own.attachments[i];

        if (const auto found = firsts.find(attachments[i].id); found != firsts.end() && found->second < count) {
            const size_t from = found->second;
            found->second = nexts[from];
            this->JoinTrack(m_own.attachments[i].visible, m_parent.attachments[from].visible, attachments[i].visible);
        }
    }

    m_out.attachments = attachments;
}

void Joiner::JoinLateKeys() {
    const std::span<std::span<const ModelLateKeys>> all = m_arena.Make<std::span<const ModelLateKeys>>(this->Count());
    std::ranges::copy(m_own.lateKeys, all.begin());

    for (size_t i = 0; i < m_added.size(); i++) {
        std::span<const ModelLateKeys>& lists = all[this->OwnCount() + i];

        if (m_played[i] != NONE) {
            lists = all[m_played[i]];
            continue;
        }

        if (m_added[i] >= m_parent.lateKeys.size()) {
            continue;
        }

        std::vector<ModelLateKeys> found;

        for (ModelLateKeys list : m_parent.lateKeys[m_added[i]]) {
            if (list.kind < KINDS && m_slots[list.kind][list.slot] >= 0) {
                list.slot = static_cast<uint32_t>(m_slots[list.kind][list.slot]);
                found.push_back(list);
            }
        }

        lists = m_arena.Copy<ModelLateKeys>(std::as_bytes(std::span(found)), found.size());
    }

    m_out.lateKeys = all;
}

void Joiner::JoinKeysFiles() {
    if (m_own.keysFiles.empty()) {
        m_out.keysFiles = m_parent.keysFiles;
        return;
    }

    std::unordered_set<uint32_t> added;

    for (const uint16_t one : m_added) {
        added.insert(NameOf(m_parent.sequences[one].id, m_parent.sequences[one].variation));
    }

    // The keys of a sequence the parent alone has are in its file: one the skeleton names for it is for no sequence of its own.
    std::vector<SkeletonData::KeysFile> files;
    std::ranges::copy_if(m_own.keysFiles, std::back_inserter(files), [&](const SkeletonData::KeysFile& one) { return !added.contains(NameOf(one.id, one.variation)); });
    std::ranges::copy_if(m_parent.keysFiles, std::back_inserter(files), [&](const SkeletonData::KeysFile& one) { return added.contains(NameOf(one.id, one.variation)); });

    m_out.keysFiles = m_arena.Copy<SkeletonData::KeysFile>(std::as_bytes(std::span(files)), files.size());
}

bool Joiner::Join() {
    if (m_own.sequences.size() + m_parent.sequences.size() >= NONE) {
        return false;
    }

    for (size_t kind = 0; kind < KINDS; kind++) {
        m_slots[kind].assign(m_parent.tracks.byKind[kind], -1);
    }

    m_out.globalLoops = m_own.globalLoops;
    m_out.keyBones = m_own.keyBones;
    m_out.attachmentLookup = m_own.attachmentLookup;
    m_out.boneSetFiles = m_own.boneSetFiles;
    m_out.parentFile = m_own.parentFile;
    m_out.keysInParts = m_own.keysInParts;
    m_out.tracks = m_own.tracks;
    this->Choose();
    this->JoinSequences();
    this->JoinLookup();
    this->JoinBones();
    this->JoinAttachments();
    this->JoinLateKeys();
    this->JoinKeysFiles();
    return true;
}

} // namespace

} // namespace ModelReading

std::unique_ptr<SkeletonData> JoinSkeletons(const SkeletonData& skeleton, const SkeletonData& parent, ReadReport& report) {
    using namespace ModelReading;
    return ReadGuarded(report, "skeleton", [&]() -> std::unique_ptr<SkeletonData> {
        const size_t tracks = size_t{ skeleton.bones.Count() } * 3 + skeleton.attachments.size();
        const size_t ceiling = MemoryCeiling(skeleton.block.size + parent.block.size);
        // Nearly all of it is the lists of the tracks.
        size_t capacity = std::min((skeleton.sequences.size() + parent.sequences.size()) * (tracks * sizeof(ModelKeys<float>) + 256) + tracks * 64 + 4096, ceiling);

        for (uint32_t pass = 0; pass < 2; pass++) {
            Arena arena(capacity, ceiling);
            auto joined = std::make_unique<SkeletonData>();

            if (!Joiner(skeleton, parent, arena, *joined).Join()) {
                report.Refuse("skeleton: it has more sequences with those of its parent than can be named");
                return nullptr;
            }

            if (arena.Spilled()) {
                capacity = arena.Needed();
                continue;
            }

            joined->block = arena.Finish();
            return joined;
        }

        report.Refuse("skeleton: memory: the second pass needed more than the first");
        return nullptr;
    });
}
