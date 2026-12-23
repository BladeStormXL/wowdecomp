#ifndef ENGINE_FORMATS_TABLES_TABLE_H
#define ENGINE_FORMATS_TABLES_TABLE_H

#include "engine/formats/tables/PackedTable.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace Formats {

/// The table a row type reads, and the layout it was written for.
struct TableLayout {
    const char* name;
    uint32_t hash;
};

/// One member of a row type: where it is in the row, and the column of the file it takes. A number of 32 bits or a
/// float for each element; `const char*` for each element of a text. `bits` as in TableColumn.
struct RowColumn {
    size_t offset;
    int32_t field;
    uint16_t elements;
    ColumnKind kind;
    uint8_t bits = 0;
};

/// A text a row points to: where it is in the file, and where its pointer is in the rows.
struct TextUse {
    const char* at;
    size_t length;
    size_t pointerAt;
};

/**
 * Copies the texts the rows of one file use into one block, and points the rows at the copies. Bytes of the file that
 * several texts share are copied once, whether the texts are the same or one is the end of another, so the block is
 * never larger than the file: a file whose every row names one long text costs the text once.
 */
inline void KeepTexts(std::vector<TextUse>& uses, std::span<std::byte> rows, std::vector<std::vector<char>>& blocks) {
    static const char EMPTY[1] = { '\0' };
    std::sort(uses.begin(), uses.end(), [](const TextUse& a, const TextUse& b) { return std::less<const char*>()(a.at, b.at); });
    // Each text with the zero that ends it; the runs of bytes they cover, counted then copied.
    size_t total = 0;
    const char* end = nullptr;
    for (const TextUse& use : uses) {
        if (use.length == 0) {
            continue;
        }
        const char* stop = use.at + use.length + 1;
        if (end == nullptr || std::less<const char*>()(end, use.at)) {
            total += use.length + 1;
            end = stop;
        } else if (std::less<const char*>()(end, stop)) {
            total += static_cast<size_t>(stop - end);
            end = stop;
        }
    }
    std::vector<char> block(total);
    size_t written = 0;
    const char* runStart = nullptr;
    size_t runAt = 0;
    end = nullptr;
    for (const TextUse& use : uses) {
        const char* text = EMPTY;
        if (use.length != 0) {
            const char* stop = use.at + use.length + 1;
            if (end == nullptr || std::less<const char*>()(end, use.at)) {
                runStart = use.at;
                runAt = written;
                std::memcpy(block.data() + written, use.at, use.length + 1);
                written += use.length + 1;
                end = stop;
            } else if (std::less<const char*>()(end, stop)) {
                std::memcpy(block.data() + written, end, static_cast<size_t>(stop - end));
                written += static_cast<size_t>(stop - end);
                end = stop;
            }
            text = block.data() + runAt + (use.at - runStart);
        }
        std::memcpy(rows.subspan(use.pointerAt, sizeof(text)).data(), &text, sizeof(text));
    }
    if (!block.empty()) {
        blocks.push_back(std::move(block)); // the bytes stay where they are: the pointers hold
    }
}

/**
 * A table as rows of the client's own type. The row type states its table and its layout:
 *
 *     struct ExampleRow {
 *         static constexpr TableLayout LAYOUT = { "Example", 0x12345678 };
 *         uint32_t id; const char* name; float size[3];
 *         static std::span<const RowColumn> Columns() {
 *             static constexpr RowColumn COLUMNS[] = {
 *                 { offsetof(ExampleRow, id), COLUMN_ID, 1, ColumnKind::U32 },
 *                 { offsetof(ExampleRow, name), 0, 1, ColumnKind::Text },
 *                 { offsetof(ExampleRow, size), 1, 3, ColumnKind::F32 },
 *             };
 *             return COLUMNS;
 *         }
 *     };
 *
 * Rows and the texts they use are copied, so the files are freed. The table is moved, never copied: its rows point
 * into its texts, and both stay where they are in memory when it moves. A loaded table is read from any thread.
 *
 * The sources come in order and the first row of an id wins: a later source adds the ids the table lacks. The stock
 * .dbc source and the rows a server sends have their place here and no reader yet.
 */
template <class Row>
class Table {
    public:
    Table() = default;
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;
    Table(Table&&) noexcept = default;
    Table& operator=(Table&&) noexcept = default;

    /**
     * Reads the sources. A refused source is left out, with its report added to `refused` (its `file` is the number of
     * the source), and the others are read: a damaged patch does not take the stock rows away. A file with another
     * layout is refused so, and its report names the table and both numbers. True when a source was read; when none
     * was, the table keeps what it held.
     *
     * A load replaces the rows and the texts: every row pointer and every text handed out before it ends with it. It
     * must not run while another thread reads the table; the caller keeps the two apart.
     */
    bool Load(std::vector<std::vector<std::byte>> sources, std::vector<ReadReport>& refused) {
        const std::span<const RowColumn> members = Row::Columns();
        std::vector<TableColumn> columns;
        for (const RowColumn& member : members) {
            columns.push_back({ "", member.field, member.elements, member.kind, member.bits });
        }
        std::vector<Row> rows;
        std::vector<std::vector<char>> texts;
        std::vector<uint32_t> ids;
        bool any = false;
        for (size_t number = 0; number < sources.size(); ++number) {
            PackedTable packed;
            ReadReport report;
            report.file = "source " + std::to_string(number);
            if (!packed.Open(std::move(sources[number]), { Row::LAYOUT.name, Row::LAYOUT.hash, columns }, report)) {
                refused.push_back(std::move(report));
                continue;
            }
            any = true;
            IdIndex known;
            known.Build(ids);
            const size_t firstRow = rows.size();
            std::vector<TextUse> uses;
            for (uint32_t rowIndex = 0; rowIndex < packed.Rows(); ++rowIndex) {
                if (known.Find(packed.Id(rowIndex)) != IdIndex::NONE) {
                    continue;
                }
                ids.push_back(packed.Id(rowIndex));
                Row row{};
                const std::span<std::byte> target = std::as_writable_bytes(std::span<Row, 1>(&row, 1));
                for (size_t column = 0; column < members.size(); ++column) {
                    const RowColumn& member = members[column];
                    for (uint32_t element = 0; element < member.elements; ++element) {
                        if (member.kind == ColumnKind::Text) {
                            const std::string_view text = packed.ReadText(rowIndex, static_cast<int32_t>(column), element);
                            uses.push_back({ text.data(), text.size(), (rows.size() - firstRow) * sizeof(Row) + member.offset + element * sizeof(const char*) });
                        } else {
                            const uint32_t value = packed.Read(rowIndex, static_cast<int32_t>(column), element);
                            std::memcpy(target.subspan(member.offset + element * sizeof(uint32_t), sizeof(value)).data(), &value, sizeof(value));
                        }
                    }
                }
                rows.push_back(row);
            }
            KeepTexts(uses, std::as_writable_bytes(std::span<Row>(rows).subspan(firstRow)), texts);
        }
        if (!any) {
            return false;
        }
        this->m_rows = std::move(rows);
        this->m_texts = std::move(texts);
        this->m_index.Build(ids);
        return true;
    }

    const Row* Find(uint32_t id) const {
        const uint32_t row = this->m_index.Find(id);
        return row == IdIndex::NONE ? nullptr : &this->m_rows[row];
    }

    std::span<const Row> Rows() const { return this->m_rows; }

    private:
    std::vector<Row> m_rows;
    IdIndex m_index;
    std::vector<std::vector<char>> m_texts; // one block for each source that has texts
};

} // namespace Formats

#endif
