#ifndef ENGINE_FORMATS_TABLES_TABLE_H
#define ENGINE_FORMATS_TABLES_TABLE_H

#include "engine/formats/tables/PackedTable.h"

#include <cstring>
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
/// float for each element; `const char*` for each element of a text.
struct RowColumn {
    size_t offset;
    int32_t field;
    uint16_t elements;
    ColumnKind kind;
};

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
 * A file with another layout is refused: the fault names the table and both numbers. Rows and texts are copied, so the
 * file is freed; the address of a row holds as long as the table. A loaded table is read from any thread.
 *
 * The sources come in order and the first row of an id wins: a later source adds the ids the table lacks. The stock
 * .dbc source and the rows a server sends have their place here and no reader yet.
 */
template <class Row>
class Table {
    public:
    bool Load(std::vector<std::vector<std::byte>> sources, std::string& fault) {
        this->m_rows.clear();
        this->m_text.clear();
        const std::span<const RowColumn> members = Row::Columns();
        std::vector<TableColumn> columns;
        for (const RowColumn& member : members) {
            columns.push_back({ "", member.field, member.elements, member.kind });
        }
        std::vector<uint32_t> ids;
        std::vector<std::pair<size_t, size_t>> texts; // where the pointer is in m_rows, where the text is in m_text
        for (std::vector<std::byte>& source : sources) {
            PackedTable packed;
            if (!packed.Open(std::move(source), { Row::LAYOUT.name, Row::LAYOUT.hash, columns }, fault)) {
                return false;
            }
            IdIndex known;
            known.Build(ids);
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
                            texts.emplace_back(this->m_rows.size() * sizeof(Row) + member.offset + element * sizeof(const char*), this->m_text.size());
                            this->m_text.append(text);
                            this->m_text.push_back('\0');
                        } else {
                            const uint32_t value = packed.Read(rowIndex, static_cast<int32_t>(column), element);
                            std::memcpy(target.subspan(member.offset + element * sizeof(uint32_t), sizeof(value)).data(), &value, sizeof(value));
                        }
                    }
                }
                this->m_rows.push_back(row);
            }
        }
        // The text block is whole: its addresses no longer move.
        const std::span<std::byte> rows = std::as_writable_bytes(std::span<Row>(this->m_rows));
        for (const auto& [pointerAt, textAt] : texts) {
            const char* text = this->m_text.data() + textAt;
            std::memcpy(rows.subspan(pointerAt, sizeof(text)).data(), &text, sizeof(text));
        }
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
    std::string m_text;
};

} // namespace Formats

#endif
