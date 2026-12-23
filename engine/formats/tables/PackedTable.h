#ifndef ENGINE_FORMATS_TABLES_PACKEDTABLE_H
#define ENGINE_FORMATS_TABLES_PACKEDTABLE_H

#include "engine/formats/Bytes.h"
#include "engine/formats/tables/IdIndex.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Formats {

/// What a column holds. A number of 64 bits is two U32 elements, the low word first.
enum class ColumnKind : uint8_t {
    U32 = 1,
    I32 = 2, ///< the sign is extended from the width the field has in the file
    F32 = 3,
    Text = 4,
};

/// In place of a field number: the id of the row, and the key of the relationship block, which is no field.
inline constexpr int32_t COLUMN_ID = -1;
inline constexpr int32_t COLUMN_PARENT = -2;

/// One column of a layout: a name, the field of the file it reads, how many elements, and what they are.
struct TableColumn {
    std::string_view name;
    int32_t field;
    uint16_t elements;
    ColumnKind kind;
};

/// How to open a table. Without columns the fields are read by number, as the file describes them.
struct TableOpen {
    /// The name of the table, for the faults.
    std::string_view name;
    /// The layout the reader was written for. A file with another one is refused, with both numbers.
    std::optional<uint32_t> layoutHash;
    /// The layout by columns. A file whose rows hold their texts inside the row cannot be read without it: there the
    /// layout names every text field.
    std::span<const TableColumn> columns;
};

/// A part of the file that gives no row, and why.
struct SkippedSection {
    uint32_t index;
    uint64_t key;
    uint32_t records;
    const char* reason;
};

/**
 * A WDC1 or WDC5 table, with its fields left packed as in the file: the file is kept, and a value is unpacked when it
 * is asked for. Every count and offset of the file is checked once, when it is opened; a damaged file is refused whole.
 * An open table does not change, so any thread reads it without a lock.
 *
 * Rows are numbered from 0, in file order, the rows of the copy table last.
 */
class PackedTable {
    public:
    /// False when the file is refused; `fault` then starts with the name of the table.
    bool Open(std::vector<std::byte> file, const TableOpen& how, std::string& fault);

    const std::string& Name() const { return this->m_name; }
    /// "WDC1" or "WDC5".
    const char* Format() const { return this->m_wdc5 ? "WDC5" : "WDC1"; }
    uint32_t LayoutHash() const { return this->m_layoutHash; }
    uint32_t TableHash() const { return this->m_tableHash; }
    /// Whether the rows hold their texts inside the row (the file has an offset map).
    bool Sparse() const { return this->m_sparse; }
    size_t FileSize() const { return this->m_file.size(); }
    std::span<const SkippedSection> Skipped() const { return this->m_skipped; }
    /// Rows of the copy table left out: their source is in a skipped section, or their id is already a row.
    uint32_t CopiesLeftOut() const { return this->m_copiesLeftOut; }

    uint32_t Rows() const { return static_cast<uint32_t>(this->m_ids.size()); }
    uint32_t Id(uint32_t row) const { return this->m_ids[row]; }
    /// The position of the row, or IdIndex::NONE.
    uint32_t Find(uint32_t id) const { return this->m_index.Find(id); }
    bool HasParents() const { return !this->m_parents.empty(); }
    /// The key of the relationship block; 0 for a row it does not name.
    uint32_t Parent(uint32_t row) const { return this->m_parents.empty() ? 0 : this->m_parents[row]; }

    // --- By field, as the file describes them
    uint32_t Fields() const { return static_cast<uint32_t>(this->m_fields.size()); }
    /// False for a file whose rows hold their texts inside the row and that was opened without columns: the place of a
    /// field is then unknown, and Raw gives 0.
    bool FieldsReadable() const { return !this->m_sparse || this->m_sparseKnown; }
    /// The elements of a field, in the width the file gives them.
    uint32_t Elements(uint32_t field) const { return this->m_fields[field].elements; }
    /// The bits of one element in the file: 8, 16, 24, 32 or 64, or the packed width of a packed field.
    uint32_t ElementBits(uint32_t field) const { return this->m_fields[field].elementBits; }
    /// Whether the file marks the field as signed. It does so on bit-packed fields only.
    bool FileSigned(uint32_t field) const { return this->m_fields[field].isSigned; }
    /// One element as stored, widened with zeros; a field the file marks as signed keeps its sign over 32 bits.
    uint64_t Raw(uint32_t row, uint32_t field, uint32_t element) const;
    /// The text a field names. False when the field is no text: its value leads to no text of the file.
    bool TextAt(uint32_t row, uint32_t field, uint32_t element, std::string_view& text) const;

    // --- By column, for a table opened with columns
    /// The number of a column for Read, or -1.
    int32_t Column(std::string_view name) const;
    uint32_t Columns() const { return static_cast<uint32_t>(this->m_columns.size()); }
    const TableColumn& ColumnAt(int32_t column) const { return this->m_columns[static_cast<size_t>(column)].column; }
    /// One element as a word of 32 bits: the bits of a float for F32, 0 for a text. An element the column does not
    /// have gives 0.
    uint32_t Read(uint32_t row, int32_t column, uint32_t element = 0) const;
    /// The text of a Text column; it lives as long as the table.
    std::string_view ReadText(uint32_t row, int32_t column, uint32_t element = 0) const;

    private:
    enum class Storage : uint8_t { Plain, Bits, Common, Indexed, IndexedArray, SignedBits };

    struct Field {
        uint32_t offsetBits = 0;
        uint32_t sizeBits = 0;
        uint32_t elementBits = 0;
        uint32_t elements = 0;
        Storage storage = Storage::Plain;
        bool isSigned = false;
        bool isText = false;
        uint32_t extraAt = 0;      // in the pallet or the common block, as a file offset
        uint32_t extraCount = 0;   // values of 32 bits (pallet), or pairs (common)
        uint32_t defaultValue = 0;
        uint32_t commonFirst = 0;  // in m_common
    };

    struct Section {
        size_t recordsAt = 0;
        size_t recordsSize = 0;
        size_t stringsAt = 0;
        size_t stringsSize = 0;
        uint64_t virtualRecords = 0; // the place of its records and of its texts when all sections are laid end to end
        uint64_t virtualStrings = 0;
        bool skipped = false;
    };

    struct BoundColumn {
        TableColumn column;
        std::string name;
    };

    struct Header;

    bool Fail(std::string& fault, const std::string& reason) const;
    bool ReadLayout(const Header& header, std::string& fault);
    bool ReadSections(const Header& header, std::string& fault);
    bool ReadSparseRows(const Header& header, const Section& section, size_t mapAt, size_t mapCount, size_t mapIdsAt, bool mapByRange, std::vector<uint32_t>& recordOfRow, std::string& fault);
    bool ReadRelationship(const Header& header, size_t at, size_t size, size_t firstRow, const std::vector<uint32_t>& recordOfRow, std::string& fault);
    bool AddCopies(const std::vector<std::pair<uint32_t, uint32_t>>& copies, std::string& fault);
    bool BindColumns(const TableOpen& how, std::string& fault);
    bool PlaceSparseFields(std::string& fault);
    bool CheckValues(std::string& fault);
    uint32_t FieldAt(uint32_t row, uint32_t field) const;
    uint64_t Bits(size_t at, uint32_t offsetBits, uint32_t sizeBits) const;
    Bytes File() const { return Bytes(this->m_file); }

    std::vector<std::byte> m_file;
    std::string m_name;
    bool m_wdc5 = false;
    bool m_sparse = false;
    bool m_sparseKnown = false;
    uint32_t m_layoutHash = 0;
    uint32_t m_tableHash = 0;
    uint32_t m_recordSize = 0;
    uint32_t m_idField = 0;
    uint64_t m_allRecords = 0;
    uint32_t m_copiesLeftOut = 0;
    std::vector<Field> m_fields;
    std::vector<Section> m_sections;
    std::vector<SkippedSection> m_skipped;
    std::vector<std::pair<uint32_t, uint32_t>> m_common; // id, value; sorted by id inside the part of each field
    std::vector<uint32_t> m_ids;
    std::vector<uint32_t> m_parents;
    std::vector<uint32_t> m_rowAt;        // where the record of a row starts in the file
    std::vector<uint16_t> m_rowSize;      // sparse: the bytes of the record
    std::vector<uint32_t> m_copyOf;       // with a copy table: the row a row is a copy of, or itself
    std::vector<uint16_t> m_sparseFields; // sparse with texts: where each field starts in the record, row by row
    std::vector<BoundColumn> m_columns;
    IdIndex m_index;
};

} // namespace Formats

#endif
