#pragma once

#include <cstdint>
#include "engine/storm/stpl.h"

struct M2Element;

/**
 * An element in a list to be ordered. The order is four words, then the number of the element, which for the batches of a
 * model is their order in its file.
 *
 * Nothing in it is an address, for two runs to draw the same scene in the same order: where two surfaces have the same
 * depth, the last one drawn is seen. It is total: any sort gives the same list.
 */
struct M2SortItem {
    /// Blended with a sum: neighbours that are can change places.
    static constexpr uint32_t ADDITIVE = 0x80000000;
    static constexpr uint32_t NOT_PARTICLE = 0x40000000;

    uint64_t m_word; // The first word, which decides most of the time. The sort uses this place for the next ones.
    uint32_t m_element; // Index in CM2Scene::m_elements, and of its M2SortKey.
    uint32_t m_additive; // In the blended passes: the flags above, and the material of a particle under them.
};

/** The rest of the order of an element, read where the first word is not enough. */
struct M2SortKey {
    uint64_t m_words[3];
    uint64_t m_texture; // Of a particle: a number for its texture.
};

/** Memory a sort works in, kept from one frame to the next. Two sorts at the same time need one each. */
struct M2SortRoom {
    TSGrowableArray<M2SortItem> m_moved;
    TSGrowableArray<M2SortItem> m_run;
};

/** Mixes a value into a hash. */
inline uint64_t M2MixHash(uint64_t hash, uint64_t value) {
    hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
    return hash ^ hash >> 32;
}

/** The first pass: layer after layer, for those of a model to stay in order, then what costs least to change. */
void MakeOpaqueKey(const M2Element& element, M2SortItem& item, M2SortKey& key);

/**
 * The first pass, for an element that may be drawn in a group (M2Element::GROUPED). Layer after layer too, then those that share a
 * pipeline, then those of one batch of a file: a model that joins its parts has triangles of its own, and keeps them together.
 *
 * @param formula  GXVK_FORMULA_*
 */
void MakeGroupedKey(const M2Element& element, uint32_t formula, M2SortItem& item, M2SortKey& key);

/**
 * The blended passes: from far to near, and the copies that only write the depth before the others.
 *
 * Elements of one model that tie follow their place in its file. The sort of the original left them as its comparisons with
 * all the others happened to: for these, another order can show anywhere they overlap, since the one drawn last is blended
 * over the other, and not only where the depths are equal.
 *
 * @param addParticles  whether every particle counts as additive
 */
void MakeTransparentKey(const M2Element& element, bool addParticles, M2SortItem& item, M2SortKey& key);

/**
 * The models of a group are neighbours, and the groups follow the files.
 *
 * @param group  a number of the group: of the groups of one batch of a file, the least comes first
 */
void MakeDoodadKey(const M2Element& element, uint32_t group, M2SortItem& item, M2SortKey& key);

/**
 * Makes the room the two sorts below need, which allocate nothing themselves: they may run on any thread.
 *
 * @param additiveRuns  whether the list goes to SortAdditiveRuns too
 */
void MakeSortRoom(M2SortRoom& room, uint32_t count, bool additiveRuns);

/** @param keys  by number of element */
void SortElements(M2SortItem* items, const M2SortKey* keys, uint32_t count, M2SortRoom& room);

/**
 * In each run of additive elements of a sorted list, whose order does not show, puts the particles first, those one draw can
 * show together next to each other. The rest keeps the order it had.
 */
void SortAdditiveRuns(M2SortItem* items, const M2SortKey* keys, uint32_t count, M2SortRoom& room);
