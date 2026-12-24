#pragma once

#include "engine/formats/tables/Table.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

/**
 * What a table of rows was made of, in words, and a walk over all it holds. Shared by the checks that load the tables
 * from loose files and by the one that asks the client for the tables it loaded.
 */
namespace TableReport {

struct Totals {
    unsigned tables = 0;
    unsigned sources = 0;
    unsigned refused = 0;      ///< files left out: another layout, or damaged
    uint64_t rows = 0;
    uint64_t stockRows = 0;
    uint64_t added = 0;        ///< rows the newer files gave
    uint64_t doubled = 0;      ///< rows of a newer file whose id the table had
    uint64_t leftOut = 0;      ///< rows the rule of a table left out
    uint64_t texts = 0;
    uint64_t badTexts = 0;     ///< texts that are not UTF-8
    uint64_t wrongRows = 0;    ///< rows their own id does not find
};

/// Whether the bytes are a text in UTF-8, with no character written longer than it needs to be.
inline bool IsUtf8(std::string_view text) {
    size_t at = 0;
    while (at < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[at]);
        const size_t more = lead < 0x80 ? 0 : lead >= 0xC2 && lead < 0xE0 ? 1 : lead >= 0xE0 && lead < 0xF0 ? 2 : lead >= 0xF0 && lead < 0xF5 ? 3 : 4;
        if (more == 4 || at + more >= text.size() + (more == 0 ? 1 : 0)) {
            return false;
        }
        for (size_t i = 1; i <= more; ++i) {
            if ((static_cast<unsigned char>(text[at + i]) & 0xC0) != 0x80) {
                return false;
            }
        }
        at += more + 1;
    }
    return true;
}

/// The text members of a row type, by their place in the row: those of the newer file, and those only the 3.3.5 file has.
template <class Row>
std::vector<size_t> TextMembers() {
    std::vector<size_t> places;
    const auto add = [&](std::span<const Formats::RowColumn> columns) {
        for (const Formats::RowColumn& column : columns) {
            for (uint32_t element = 0; column.kind == Formats::ColumnKind::Text && element < column.elements; ++element) {
                const size_t place = column.offset + element * sizeof(const char*);
                if (std::find(places.begin(), places.end(), place) == places.end()) {
                    places.push_back(place);
                }
            }
        }
    };
    add(Row::Columns());
    if constexpr (Formats::ReadsStock<Row>) {
        add(Row::StockColumns());
    }
    return places;
}

/// Reads every row and every text of a table and asks it for every id: a wrong address inside it is met. The sum is
/// of no use but to keep the reads.
template <class Row>
uint64_t Walk(const Formats::Table<Row>& table, Totals* totals = nullptr) {
    static const std::vector<size_t> TEXTS = TextMembers<Row>();
    uint64_t sum = 0;
    const auto walk = [&](const Row& row, bool shadow) {
        const std::span<const std::byte> bytes = std::as_bytes(std::span<const Row, 1>(&row, 1));
        for (const size_t place : TEXTS) {
            const char* text = nullptr;
            std::memcpy(&text, bytes.subspan(place, sizeof(text)).data(), sizeof(text));
            const std::string_view view(text ? text : "");
            sum += view.size() + (view.empty() ? 0 : static_cast<unsigned char>(view.back()));
            if (totals) {
                totals->texts += 1;
                totals->badTexts += IsUtf8(view) ? 0 : 1;
            }
        }
        const Formats::SourceKind kind = table.KindOf(row);
        const Row* found = shadow ? table.FindOf(kind, row.id) : table.Find(row.id);
        // Two rows of one id inside one file: the id finds one of them.
        const bool right = found != nullptr && found->id == row.id && (shadow || table.FindOf(kind, row.id) == found);
        sum += row.id + static_cast<uint64_t>(kind);
        if (totals && !right) {
            totals->wrongRows += 1;
        }
    };
    for (const Row& row : table.Rows()) {
        walk(row, false);
    }
    for (const Row& row : table.Shadowed()) {
        walk(row, true);
    }
    return sum;
}

inline std::string IdList(const std::vector<uint32_t>& ids) {
    std::string text;
    for (size_t i = 0; i < ids.size() && i < 12; ++i) {
        text += (i ? " " : "") + std::to_string(ids[i]);
    }
    if (ids.size() > 12) {
        text += " ... " + std::to_string(ids.back());
    }
    return ids.empty() ? "none" : text + " (" + std::to_string(ids.size()) + ")";
}

/// Prints what the table holds and where it came from, and adds it to the totals.
template <class Row>
void Print(const Formats::Table<Row>& table, std::span<const Formats::ReadReport> refused, Totals& totals) {
    std::vector<uint32_t> added;
    std::vector<uint32_t> both;
    uint64_t stock = 0;
    for (const Row& row : table.Rows()) {
        if (table.KindOf(row) == Formats::SourceKind::Modern) {
            added.push_back(row.id);
        } else {
            stock += 1;
        }
    }
    for (const Row& row : table.Shadowed()) {
        both.push_back(row.id);
    }
    std::sort(added.begin(), added.end());
    std::sort(both.begin(), both.end());
    const Totals before = totals;
    Walk(table, &totals);
    totals.tables += 1;
    totals.rows += table.Rows().size();
    totals.stockRows += stock;
    totals.added += added.size();
    totals.refused += static_cast<unsigned>(refused.size());
    std::printf("%s (layout 0x%08X): %zu rows, %llu of the 3.3.5 file and %zu of newer files; %llu texts, %llu not UTF-8; %llu rows their id does not find\n", Row::LAYOUT.name, Row::LAYOUT.hash,
                table.Rows().size(), static_cast<unsigned long long>(stock), added.size(), static_cast<unsigned long long>(totals.texts - before.texts),
                static_cast<unsigned long long>(totals.badTexts - before.badTexts), static_cast<unsigned long long>(totals.wrongRows - before.wrongRows));
    if (table.Sources().empty() && refused.empty()) {
        std::printf("    no file\n");
    }
    for (const Formats::SourceCount& source : table.Sources()) {
        totals.sources += 1;
        if (!source.read) {
            std::printf("    %s: refused\n", source.file.c_str());
            continue;
        }
        totals.doubled += source.doubled;
        totals.leftOut += source.leftOut;
        std::printf("    %s: %s, %u rows, %u taken, %u of an id the table had, %u left out by the rule of the table\n", source.file.c_str(),
                    source.kind == Formats::SourceKind::Stock ? "3.3.5 file" : "newer file", source.rows, source.taken, source.doubled, source.leftOut);
        if (source.keptBack) {
            std::printf("    %s: %u more rows are in parts of the file there is no key for\n", source.file.c_str(), source.keptBack);
        }
    }
    for (const Formats::ReadReport& report : refused) {
        std::printf("    REFUSED %s\n", report.Text().c_str());
    }
    if (!added.empty() || !both.empty()) {
        std::printf("    ids added: %s\n    ids in both kinds of file: %s\n", IdList(added).c_str(), IdList(both).c_str());
    }
}

inline void PrintTotals(const Totals& totals) {
    std::printf("%u tables from %u files, %u refused: %llu rows, %llu of 3.3.5 files, %llu added by newer files, %llu of an id the table had, %llu left out by a rule; %llu texts, %llu not UTF-8; "
                "%llu rows their id does not find\n",
                totals.tables, totals.sources, totals.refused, static_cast<unsigned long long>(totals.rows), static_cast<unsigned long long>(totals.stockRows), static_cast<unsigned long long>(totals.added),
                static_cast<unsigned long long>(totals.doubled), static_cast<unsigned long long>(totals.leftOut), static_cast<unsigned long long>(totals.texts), static_cast<unsigned long long>(totals.badTexts),
                static_cast<unsigned long long>(totals.wrongRows));
}

} // namespace TableReport
