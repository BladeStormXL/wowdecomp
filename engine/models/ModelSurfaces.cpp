#include "engine/models/ModelSurfaces.h"
#include <algorithm>
#include <array>
#include <bit>
#include <iterator>
#include <numeric>
#include <ankerl/unordered_dense.h>

namespace {

constexpr uint64_t Mix(uint64_t hash, uint64_t value) {
    hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
    return hash ^ hash >> 32;
}

/**
 * A triangle by where it is: the same number for the same three places, in any order.
 *
 * @param placeOf  gives the place of an index
 */
template <class T>
uint64_t HashTriangle(const T& placeOf, uint32_t firstIndex) {
    std::array<uint64_t, 3> corners;

    for (uint32_t i = 0; i < 3; i++) {
        const C3Vector& place = placeOf(firstIndex + i);
        // The two zeros are one place.
        corners[i] = Mix(Mix(Mix(1, std::bit_cast<uint32_t>(place.x + 0.0f)), std::bit_cast<uint32_t>(place.y + 0.0f)), std::bit_cast<uint32_t>(place.z + 0.0f));
    }

    std::ranges::sort(corners);
    return Mix(Mix(corners[0], corners[1]), corners[2]);
}

/// Sections with something in common, each under the least of them.
class Unions {
    public:
    explicit Unions(size_t count) : m_parents(count) {
        std::iota(this->m_parents.begin(), this->m_parents.end(), 0u);
    }

    uint32_t Find(uint32_t section) const {
        while (this->m_parents[section] != section) {
            section = this->m_parents[section];
        }

        return section;
    }

    void Join(uint32_t a, uint32_t b) {
        const auto [least, most] = std::minmax({ this->Find(a), this->Find(b) });
        this->m_parents[most] = least;
    }

    private:
    std::vector<uint32_t> m_parents;
};

struct IndexRange {
    uint32_t first = 0;
    uint32_t count = 0;
};

/**
 * @param sections  the indices of each
 * @param batches  the section of each
 */
template <class T>
std::vector<uint64_t> FindShared(std::span<const IndexRange> sections, std::span<const uint32_t> batches, size_t indexCount, const T& placeOf) {
    Unions surfaces(sections.size());
    ankerl::unordered_dense::map<uint64_t, uint32_t> triangles;
    triangles.reserve(indexCount / 3);

    for (uint32_t i = 0; i < sections.size(); i++) {
        for (uint32_t index = sections[i].first; index + 3 <= sections[i].first + sections[i].count; index += 3) {
            const auto [found, added] = triangles.try_emplace(HashTriangle(placeOf, index), i);

            if (!added && found->second != i) {
                surfaces.Join(found->second, i);
            }
        }
    }

    std::vector<uint32_t> counts(sections.size());

    for (const uint32_t section : batches) {
        counts[surfaces.Find(section)]++;
    }

    std::vector<uint64_t> bits(sections.size());
    uint32_t shared = 0;

    for (uint32_t i = 0; i < counts.size(); i++) {
        if (counts[i] > 1) {
            bits[i] = 1ull << std::min(shared++, 63u);
        }
    }

    std::vector<uint64_t> result;
    result.reserve(batches.size());

    for (const uint32_t section : batches) {
        result.push_back(bits[surfaces.Find(section)]);
    }

    return result;
}

} // namespace

std::vector<uint64_t> FindSharedSurfaces(const M2SkinGeometry& geometry) {
    std::vector<IndexRange> sections;
    std::vector<uint32_t> batches;
    std::ranges::transform(geometry.sections, std::back_inserter(sections), [](const M2SkinSection& section) { return IndexRange{ section.indexStart, section.indexCount }; });
    std::ranges::transform(geometry.batches, std::back_inserter(batches), &M2Batch::m_skinSectionIndex);
    return FindShared(sections, batches, geometry.indices.size(), [&geometry](uint32_t index) -> const C3Vector& { return geometry.points[geometry.vertices[geometry.indices[index]]].m_position; });
}

std::vector<uint64_t> FindSharedSurfaces(std::span<const ModelBatch> batches, const ModelSkinGeometry& geometry) {
    std::vector<IndexRange> sections;
    std::vector<uint32_t> places;
    std::ranges::transform(geometry.sections, std::back_inserter(sections), [](const ModelSection& section) { return IndexRange{ section.firstIndex, section.indexCount }; });
    std::ranges::transform(batches, std::back_inserter(places), &ModelBatch::section);
    return FindShared(sections, places, geometry.indices.size(), [&geometry](uint32_t index) -> const C3Vector& { return geometry.vertices[geometry.indices[index]].position; });
}
