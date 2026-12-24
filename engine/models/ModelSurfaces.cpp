#include "engine/models/ModelSurfaces.h"
#include <algorithm>
#include <array>
#include <bit>
#include <numeric>
#include <ankerl/unordered_dense.h>

namespace {

constexpr uint64_t Mix(uint64_t hash, uint64_t value) {
    hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
    return hash ^ hash >> 32;
}

/// A triangle by where it is: the same number for the same three places, in any order.
uint64_t HashTriangle(const ModelGeometry& geometry, uint32_t firstIndex) {
    std::array<uint64_t, 3> corners;

    for (uint32_t i = 0; i < 3; i++) {
        const C3Vector& place = geometry.points[geometry.vertices[geometry.indices[firstIndex + i]]].m_position;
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

} // namespace

std::vector<uint64_t> FindSharedSurfaces(const ModelGeometry& geometry) {
    Unions surfaces(geometry.sections.size());
    ankerl::unordered_dense::map<uint64_t, uint32_t> triangles;
    triangles.reserve(geometry.indices.size() / 3);

    for (uint32_t i = 0; i < geometry.sections.size(); i++) {
        const M2SkinSection& section = geometry.sections[i];

        for (uint32_t index = section.indexStart; index + 3 <= static_cast<uint32_t>(section.indexStart) + section.indexCount; index += 3) {
            const auto [found, added] = triangles.try_emplace(HashTriangle(geometry, index), i);

            if (!added && found->second != i) {
                surfaces.Join(found->second, i);
            }
        }
    }

    std::vector<uint32_t> batches(geometry.sections.size());

    for (const M2Batch& batch : geometry.batches) {
        batches[surfaces.Find(batch.m_skinSectionIndex)]++;
    }

    std::vector<uint64_t> bits(geometry.sections.size());
    uint32_t shared = 0;

    for (uint32_t i = 0; i < batches.size(); i++) {
        if (batches[i] > 1) {
            bits[i] = 1ull << std::min(shared++, 63u);
        }
    }

    std::vector<uint64_t> result;
    result.reserve(geometry.batches.size());

    for (const M2Batch& batch : geometry.batches) {
        result.push_back(bits[surfaces.Find(batch.m_skinSectionIndex)]);
    }

    return result;
}
