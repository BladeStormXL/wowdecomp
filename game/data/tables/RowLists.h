#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>
#include "engine/formats/tables/Table.h"

/** Rows found by a number they name, for the tables whose rows are asked for by another number than their own. */
namespace RowLists {

/// The number, then the place of the row in its table or the number of what it leads to. Sorted.
using RowsBy = std::vector<std::pair<uint32_t, uint32_t>>;

template <class Row, class Key>
void List(const Formats::Table<Row>& table, RowsBy& list, Key key) {
    const std::span<const Row> rows = table.Rows();
    list.clear();
    list.reserve(rows.size());

    for (size_t row = 0; row < rows.size(); row++) {
        list.emplace_back(key(rows[row]), static_cast<uint32_t>(row));
    }

    std::sort(list.begin(), list.end());
}

inline std::span<const std::pair<uint32_t, uint32_t>> Of(const RowsBy& list, uint32_t key) {
    const auto first = std::lower_bound(list.begin(), list.end(), std::pair<uint32_t, uint32_t>(key, 0));
    auto last = first;

    while (last != list.end() && last->first == key) {
        ++last;
    }

    return { first, last };
}

} // namespace RowLists
