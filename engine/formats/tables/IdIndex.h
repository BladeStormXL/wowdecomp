#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace Formats {

/**
 * From the id of a row to its position: a plain array when the ids are dense, else the ids sorted. Built once, then
 * read from any thread. When two rows have the same id, the first one answers.
 */
class IdIndex {
    public:
    static constexpr uint32_t NONE = 0xFFFFFFFF;

    void Build(std::span<const uint32_t> ids) {
        this->m_dense.clear();
        this->m_sorted.clear();
        this->m_first = 0;
        if (ids.empty()) {
            return;
        }
        const auto [low, high] = std::minmax_element(ids.begin(), ids.end());
        const uint64_t span = static_cast<uint64_t>(*high) - *low + 1;
        if (span <= static_cast<uint64_t>(ids.size()) * 4 + 1024) {
            this->m_first = *low;
            this->m_dense.assign(static_cast<size_t>(span), NONE);
            for (size_t row = ids.size(); row-- > 0;) {
                this->m_dense[ids[row] - *low] = static_cast<uint32_t>(row);
            }
            return;
        }
        this->m_sorted.reserve(ids.size());
        for (size_t row = 0; row < ids.size(); ++row) {
            this->m_sorted.emplace_back(ids[row], static_cast<uint32_t>(row));
        }
        std::sort(this->m_sorted.begin(), this->m_sorted.end());
    }

    /// The position of the row, or NONE.
    uint32_t Find(uint32_t id) const {
        if (!this->m_dense.empty()) {
            const uint64_t slot = static_cast<uint64_t>(id) - this->m_first;
            return id >= this->m_first && slot < this->m_dense.size() ? this->m_dense[static_cast<size_t>(slot)] : NONE;
        }
        const auto found = std::lower_bound(this->m_sorted.begin(), this->m_sorted.end(), std::pair<uint32_t, uint32_t>(id, 0));
        return found != this->m_sorted.end() && found->first == id ? found->second : NONE;
    }

    /// Gives an id the index already has another row. An id it does not have is left alone.
    void Set(uint32_t id, uint32_t row) {
        if (!this->m_dense.empty()) {
            const uint64_t slot = static_cast<uint64_t>(id) - this->m_first;
            if (id >= this->m_first && slot < this->m_dense.size() && this->m_dense[static_cast<size_t>(slot)] != NONE) {
                this->m_dense[static_cast<size_t>(slot)] = row;
            }
            return;
        }
        const auto found = std::lower_bound(this->m_sorted.begin(), this->m_sorted.end(), std::pair<uint32_t, uint32_t>(id, 0));
        if (found != this->m_sorted.end() && found->first == id) {
            found->second = row;
        }
    }

    private:
    std::vector<uint32_t> m_dense;
    std::vector<std::pair<uint32_t, uint32_t>> m_sorted;
    uint32_t m_first = 0;
};

} // namespace Formats
