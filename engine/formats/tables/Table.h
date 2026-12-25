#pragma once

#include "engine/formats/tables/PackedTable.h"
#include "engine/formats/tables/StockTable.h"

#include <algorithm>
#include <concepts>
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

/// Where a row comes from: a table of the 3.3.5 client (.dbc) or a newer one (.db2).
enum class SourceKind : uint8_t { Stock, Modern };

/// One file of a table, with the name the reports give it.
struct TableSource {
    std::string file;
    std::vector<std::byte> bytes;
};

/// What one source gave to a table.
struct SourceCount {
    std::string file;
    SourceKind kind = SourceKind::Modern;
    bool read = false;    ///< false: the file was refused, and gave nothing
    uint32_t rows = 0;    ///< the rows of the file
    uint32_t taken = 0;   ///< those that became rows of the table
    uint32_t doubled = 0; ///< those whose id an earlier source had given: the earlier row stays
    uint32_t leftOut = 0; ///< those the rule of the table left out
    uint32_t keptBack = 0; ///< rows that are not in `rows`: those of the parts of a newer file there is no key for
};

/// The shape of the stock file of a row type: its fields of 32 bits, and which one is the id.
struct StockLayout {
    uint32_t fields;
    uint32_t idField;
};

/// A row type that a stock file fills too: it gives the shape of that file and, for each member the file has, the
/// field it takes. A member the stock file lacks keeps the value the row type gives it.
template <class Row>
concept ReadsStock = requires {
    { Row::STOCK } -> std::convertible_to<StockLayout>;
    { Row::StockColumns() } -> std::convertible_to<std::span<const RowColumn>>;
};

/// Marks the bytes of a row its members cover.
inline void MarkMembers(std::span<const RowColumn> members, std::span<bool> covered) {
    for (const RowColumn& member : members) {
        const size_t size = member.elements * (member.kind == ColumnKind::Text ? sizeof(const char*) : sizeof(uint32_t));
        const std::span<bool> bytes = covered.subspan(member.offset, size);
        std::fill(bytes.begin(), bytes.end(), true);
    }
}

/**
 * Gives a row the members its own file lacks, from the row the other kind of file has for its id. A member is taken
 * element by element: an element the file of the row has, whatever its value, stays; one it lacks takes the value of
 * the other row. A text taken so is the text of the other row itself, not a copy.
 *
 * @param row      the row that keeps its id
 * @param has      the members the file of the row gives
 * @param other    the row of the other kind of file
 * @param gives    the members the file of the other row gives
 */
template <class Row>
void FillLacking(Row& row, std::span<const RowColumn> has, const Row& other, std::span<const RowColumn> gives) {
    bool covered[sizeof(Row)] = {};
    MarkMembers(has, covered);
    const std::span<std::byte> target = std::as_writable_bytes(std::span<Row, 1>(&row, 1));
    const std::span<const std::byte> source = std::as_bytes(std::span<const Row, 1>(&other, 1));
    for (const RowColumn& member : gives) {
        const size_t size = member.kind == ColumnKind::Text ? sizeof(const char*) : sizeof(uint32_t);
        for (uint32_t element = 0; element < member.elements; ++element) {
            const size_t at = member.offset + element * size;
            if (!covered[at]) {
                std::memcpy(target.subspan(at, size).data(), source.subspan(at, size).data(), size);
            }
        }
    }
}

/// How a table is put together from its sources.
template <class Row>
struct TableRule {
    /// The newer files are read before the stock one, so their row is the row of an id both have. It is then filled
    /// column by column: what the newer file has no column for is taken from the row of the 3.3.5 file (FillLacking).
    bool modernWins = false;
    /// Whether a row joins the table: asked for each row of an id the table lacks, with the rows it holds so far and
    /// the kind of file each came from. Empty: every row joins.
    std::function<bool(const Row& row, SourceKind kind, std::span<const Row> held, std::span<const SourceKind> kinds)> accept;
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
 * A row type the 3.3.5 client has a file for adds `STOCK` and `StockColumns()` (see ReadsStock): the fields of a stock
 * record are numbered from 0 and are 32 bits each.
 *
 * Rows and the texts they use are copied, so the files are freed. The table is moved, never copied: its rows point
 * into its texts, and both stay where they are in memory when it moves. A loaded table is read from any thread.
 *
 * The sources come in order and the first row of an id wins: a later source adds the ids the table lacks. The row
 * that lost an id to a source of the other kind is kept apart, whole, and FindOf gives it: a row that names other rows
 * can then be followed inside its own kind of file. Two rows of one id are mixed in one case only: where the newer
 * file wins (TableRule::modernWins), its row takes from the row of the 3.3.5 file the members the newer file has no
 * column for, so a member only the 3.3.5 file has is never empty in a row both files have. The rows a server sends
 * have their place after the files and no reader yet.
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
     * Reads the sources. The kind of each one is told by how its bytes start. A refused source is left out, with its
     * report added to `refused`, and the others are read: a damaged patch does not take the stock rows away. A file
     * with another layout is refused so, and its report names the table and both numbers. True when a source was read;
     * when none was, the table keeps what it held.
     *
     * A load replaces the rows and the texts: every row pointer and every text handed out before it ends with it. It
     * must not run while another thread reads the table; the caller keeps the two apart.
     */
    bool Load(std::vector<TableSource> sources, const TableRule<Row>& rule, std::vector<ReadReport>& refused) {
        if (rule.modernWins) {
            std::stable_partition(sources.begin(), sources.end(), [](const TableSource& source) { return !StockTable::Is(source.bytes); });
        }
        Loading loading;
        bool any = false;
        for (TableSource& source : sources) {
            SourceCount count;
            count.file = source.file;
            count.kind = StockTable::Is(source.bytes) ? SourceKind::Stock : SourceKind::Modern;
            ReadReport report;
            report.file = source.file;
            loading.known.Build(loading.ids);
            loading.shadowed.Build(loading.shadowIds);
            const Marks marks = loading.Mark();
            const bool read = count.kind == SourceKind::Stock ? ReadStock(std::move(source.bytes), rule, loading, count, report) : ReadModern(std::move(source.bytes), rule, loading, count, report);
            if (!read) {
                loading.Rewind(marks);
                count = SourceCount{ source.file, count.kind };
                refused.push_back(std::move(report));
            } else {
                any = true;
                count.read = true;
                KeepTexts(loading.uses, std::as_writable_bytes(std::span<Row>(loading.rows).subspan(marks.rows)), loading.texts);
                KeepTexts(loading.shadowUses, std::as_writable_bytes(std::span<Row>(loading.shadows).subspan(marks.shadows)), loading.texts);
            }
            loading.uses.clear();
            loading.shadowUses.clear();
            loading.counts.push_back(std::move(count));
        }
        if (!any) {
            return false;
        }
        this->m_rows = std::move(loading.rows);
        this->m_kinds = std::move(loading.kinds);
        this->m_shadows = std::move(loading.shadows);
        this->m_shadowKinds = std::move(loading.shadowKinds);
        this->m_texts = std::move(loading.texts);
        this->m_sources = std::move(loading.counts);
        this->m_index.Build(loading.ids);
        this->m_shadowIndex.Build(loading.shadowIds);
        // Two rows of one id inside a 3.3.5 file: the 3.3.5 client finds the last one by its id.
        for (size_t row = 0; row < this->m_rows.size(); ++row) {
            if (this->m_kinds[row] == SourceKind::Stock) {
                this->m_index.Set(loading.ids[row], static_cast<uint32_t>(row));
            }
        }
        // The same for the rows that lost their id to a newer one: FindOf gives the last record too.
        for (size_t shadow = 0; shadow < this->m_shadows.size(); ++shadow) {
            if (this->m_shadowKinds[shadow] == SourceKind::Stock) {
                this->m_shadowIndex.Set(loading.shadowIds[shadow], static_cast<uint32_t>(shadow));
            }
        }
        if constexpr (ReadsStock<Row>) {
            // In the order of the file: of two records of one id in a 3.3.5 file the last one counts, as its id finds it.
            for (size_t shadow = 0; rule.modernWins && shadow < this->m_shadows.size(); ++shadow) {
                const uint32_t row = this->m_index.Find(loading.shadowIds[shadow]);
                if (this->m_shadowKinds[shadow] == SourceKind::Stock && row != IdIndex::NONE && this->m_kinds[row] == SourceKind::Modern) {
                    FillLacking(this->m_rows[row], Row::Columns(), this->m_shadows[shadow], Row::StockColumns());
                }
            }
        }
        return true;
    }

    /// The sources named by their number, every row taken.
    bool Load(std::vector<std::vector<std::byte>> sources, std::vector<ReadReport>& refused) {
        std::vector<TableSource> named;
        for (size_t number = 0; number < sources.size(); ++number) {
            named.push_back({ "source " + std::to_string(number), std::move(sources[number]) });
        }
        return this->Load(std::move(named), {}, refused);
    }

    const Row* Find(uint32_t id) const {
        const uint32_t row = this->m_index.Find(id);
        return row == IdIndex::NONE ? nullptr : &this->m_rows[row];
    }

    /// The row a file of this kind gave the id: the row of the table when it is of that kind, else the row that lost
    /// the id to the other kind, else none.
    const Row* FindOf(SourceKind kind, uint32_t id) const {
        const uint32_t row = this->m_index.Find(id);
        if (row != IdIndex::NONE && this->m_kinds[row] == kind) {
            return &this->m_rows[row];
        }
        const uint32_t shadow = this->m_shadowIndex.Find(id);
        return shadow != IdIndex::NONE && this->m_shadowKinds[shadow] == kind ? &this->m_shadows[shadow] : nullptr;
    }

    std::span<const Row> Rows() const { return this->m_rows; }
    /// The kind of file a row of Rows() or of FindOf comes from.
    SourceKind KindOf(const Row& row) const {
        const Row* first = this->m_rows.data();
        const Row* at = &row;
        if (!std::less<const Row*>()(at, first) && std::less<const Row*>()(at, first + this->m_rows.size())) {
            return this->m_kinds[static_cast<size_t>(at - first)];
        }
        return this->m_shadowKinds[static_cast<size_t>(at - this->m_shadows.data())];
    }
    /// The rows that lost their id to a row of the other kind.
    std::span<const Row> Shadowed() const { return this->m_shadows; }
    /// What each source gave, in the order they were read.
    std::span<const SourceCount> Sources() const { return this->m_sources; }

    /// The rows, for the one who loaded the table to finish them before anyone reads it: a value worked out from the
    /// others, a unit changed. Never while another thread reads the table.
    std::span<Row> Finish() { return this->m_rows; }

    private:
    struct Marks {
        size_t rows, shadows, texts;
    };

    /// The table while its sources are read.
    struct Loading {
        std::vector<Row> rows, shadows;
        std::vector<SourceKind> kinds;
        std::vector<uint32_t> ids, shadowIds;
        std::vector<std::vector<char>> texts;
        std::vector<TextUse> uses, shadowUses; // of the source being read
        std::vector<SourceCount> counts;
        IdIndex known, shadowed;               // what the sources before this one gave
        std::vector<SourceKind> shadowKinds;
        PackedTable packed;                    // the file being read: the texts of its rows are copied once all are read
        StockTable stock;

        Marks Mark() const { return { this->rows.size(), this->shadows.size(), this->texts.size() }; }
        void Rewind(const Marks& marks) {
            this->rows.resize(marks.rows);
            this->kinds.resize(marks.rows);
            this->ids.resize(marks.rows);
            this->shadows.resize(marks.shadows);
            this->shadowIds.resize(marks.shadows);
            this->shadowKinds.resize(marks.shadows);
            this->texts.resize(marks.texts);
        }
    };

    /// Puts a row that was read where it belongs. `texts` are those of the row, placed from its own start.
    static void Place(const Row& row, uint32_t id, SourceKind kind, const std::vector<TextUse>& texts, const TableRule<Row>& rule, Loading& loading, const Marks& marks, SourceCount& count) {
        const uint32_t earlier = loading.known.Find(id);
        if (earlier != IdIndex::NONE) {
            count.doubled += 1;
            if (loading.kinds[earlier] != kind && loading.shadowed.Find(id) == IdIndex::NONE) {
                for (const TextUse& use : texts) {
                    loading.shadowUses.push_back({ use.at, use.length, (loading.shadows.size() - marks.shadows) * sizeof(Row) + use.pointerAt });
                }
                loading.shadows.push_back(row);
                loading.shadowIds.push_back(id);
                loading.shadowKinds.push_back(kind);
            }
            return;
        }
        if (rule.accept && !rule.accept(row, kind, std::span<const Row>(loading.rows), std::span<const SourceKind>(loading.kinds))) {
            count.leftOut += 1;
            return;
        }
        for (const TextUse& use : texts) {
            loading.uses.push_back({ use.at, use.length, (loading.rows.size() - marks.rows) * sizeof(Row) + use.pointerAt });
        }
        loading.rows.push_back(row);
        loading.kinds.push_back(kind);
        loading.ids.push_back(id);
        count.taken += 1;
    }

    static void SetWord(Row& row, size_t offset, uint32_t value) {
        const std::span<std::byte> target = std::as_writable_bytes(std::span<Row, 1>(&row, 1));
        std::memcpy(target.subspan(offset, sizeof(value)).data(), &value, sizeof(value));
    }

    static bool ReadModern(std::vector<std::byte> bytes, const TableRule<Row>& rule, Loading& loading, SourceCount& count, ReadReport& report) {
        const std::span<const RowColumn> members = Row::Columns();
        std::vector<TableColumn> columns;
        for (const RowColumn& member : members) {
            columns.push_back({ "", member.field, member.elements, member.kind, member.bits });
        }
        PackedTable& packed = loading.packed;
        if (!packed.Open(std::move(bytes), { Row::LAYOUT.name, Row::LAYOUT.hash, columns }, report)) {
            return false;
        }
        const Marks marks = loading.Mark();
        count.rows = packed.Rows();
        for (const SkippedSection& section : packed.Skipped()) {
            count.keptBack += section.records;
        }
        std::vector<TextUse> texts;
        for (uint32_t rowIndex = 0; rowIndex < packed.Rows(); ++rowIndex) {
            Row row{};
            texts.clear();
            for (size_t column = 0; column < members.size(); ++column) {
                const RowColumn& member = members[column];
                for (uint32_t element = 0; element < member.elements; ++element) {
                    if (member.kind == ColumnKind::Text) {
                        const std::string_view text = packed.ReadText(rowIndex, static_cast<int32_t>(column), element);
                        texts.push_back({ text.data(), text.size(), member.offset + element * sizeof(const char*) });
                    } else {
                        SetWord(row, member.offset + element * sizeof(uint32_t), packed.Read(rowIndex, static_cast<int32_t>(column), element));
                    }
                }
            }
            Place(row, packed.Id(rowIndex), SourceKind::Modern, texts, rule, loading, marks, count);
        }
        return true;
    }

    static bool ReadStock(std::vector<std::byte> bytes, const TableRule<Row>& rule, Loading& loading, SourceCount& count, ReadReport& report) {
        if constexpr (ReadsStock<Row>) {
            const StockLayout layout = Row::STOCK;
            const std::span<const RowColumn> members = Row::StockColumns();
            StockTable& stock = loading.stock;
            if (!stock.Open(std::move(bytes), Row::LAYOUT.name, layout.fields, report)) {
                return false;
            }
            for (const RowColumn& member : members) {
                if (member.field < 0 || static_cast<uint64_t>(member.field) + member.elements > layout.fields) {
                    return report.Refuse(std::string(Row::LAYOUT.name) + ": a member of the row is read from a field the 3.3.5 file does not have");
                }
            }
            const Marks marks = loading.Mark();
            count.rows = stock.Rows();
            std::vector<TextUse> texts;
            for (uint32_t rowIndex = 0; rowIndex < stock.Rows(); ++rowIndex) {
                Row row{};
                texts.clear();
                for (const RowColumn& member : members) {
                    for (uint32_t element = 0; element < member.elements; ++element) {
                        const uint32_t field = static_cast<uint32_t>(member.field) + element;
                        if (member.kind == ColumnKind::Text) {
                            std::string_view text;
                            if (!stock.Text(rowIndex, field, text)) {
                                return report.Refuse(std::string(Row::LAYOUT.name) + ": field " + std::to_string(field) + " of the record " + std::to_string(rowIndex) + " names no text of the file");
                            }
                            texts.push_back({ text.data(), text.size(), member.offset + element * sizeof(const char*) });
                        } else {
                            SetWord(row, member.offset + element * sizeof(uint32_t), stock.Read(rowIndex, field));
                        }
                    }
                }
                Place(row, stock.Read(rowIndex, layout.idField), SourceKind::Stock, texts, rule, loading, marks, count);
            }
            return true;
        } else {
            return report.Refuse(std::string(Row::LAYOUT.name) + ": the 3.3.5 client has no table of this name, and its rows are not read from one");
        }
    }

    std::vector<Row> m_rows;
    std::vector<SourceKind> m_kinds;        // of each row
    std::vector<Row> m_shadows;             // the rows that lost their id to the other kind
    std::vector<SourceKind> m_shadowKinds;
    IdIndex m_index;
    IdIndex m_shadowIndex;
    std::vector<std::vector<char>> m_texts; // one block for each source that has texts
    std::vector<SourceCount> m_sources;
};

} // namespace Formats
