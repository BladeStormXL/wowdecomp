#ifndef TOOLS_FORMATS_TEST_BUILT_H
#define TOOLS_FORMATS_TEST_BUILT_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * Files made in code, byte by byte from the pages of the formats, for the tests of the readers: no file of the game
 * is needed, and a test knows every value it wrote. A table is described by its fields and its rows, and written as
 * the page of its format lays it out; the places of its blocks are given back, for a test that damages one.
 */
namespace Built {

/// Bytes written one number after another, the low byte first.
struct Writer {
    std::vector<std::byte> bytes;

    void U8(uint32_t value) { this->bytes.push_back(static_cast<std::byte>(value & 0xFF)); }
    void U16(uint32_t value);
    void U32(uint32_t value);
    void U64(uint64_t value);
    void Zero(size_t count) { this->bytes.resize(this->bytes.size() + count); }
    void Text(std::string_view text); ///< the characters, without a zero
    void Append(const std::vector<std::byte>& more) { this->bytes.insert(this->bytes.end(), more.begin(), more.end()); }
    /// Writes over four bytes that are already there.
    void Set32(size_t at, uint32_t value);
    size_t Size() const { return this->bytes.size(); }
};

void Set32(std::vector<std::byte>& bytes, size_t at, uint32_t value);
void Set16(std::vector<std::byte>& bytes, size_t at, uint32_t value);

/// How a field is stored, with the numbers the format gives each way.
enum class Store : uint32_t { Plain = 0, Bits = 1, Common = 2, Pallet = 3, PalletArray = 4, SignedBits = 5 };

struct Field {
    Store store = Store::Plain;
    uint32_t bits = 32;        ///< of one element: 8 to 64 for a plain field, 1 to 32 for bits, the bits of the index for a pallet
    uint32_t elements = 1;
    bool text = false;         ///< a plain field of 32 bits that names a text; in a file with an offset map, the text itself
    bool isSigned = false;     ///< bits: the flag that says the value has a sign
    uint32_t defaultValue = 0; ///< common: the value of the rows that are not listed
    uint32_t junk = 0;         ///< pallet and common: bits set above the value, as a writer may leave them
};

struct Row {
    uint32_t id = 0;
    /// For each field its elements; a number of 64 bits is two words, the low one first. A text field has none.
    std::vector<std::vector<uint32_t>> values;
    /// For each field its text, when it is one.
    std::vector<std::string> texts;
    bool hasParent = false;
    uint32_t parent = 0;
};

struct Section {
    uint64_t key = 0; ///< not zero: the rows are encrypted, and a reader without the key skips them
    std::vector<Row> rows;
    std::vector<std::pair<uint32_t, uint32_t>> copies; ///< the new id, the id of the row it copies
};

struct Table {
    bool wdc5 = true;
    bool idList = true;         ///< the ids in a list of their own; else in the field `idField` of the row
    uint32_t idField = 0;
    bool offsetMap = false;     ///< rows of any size with their texts inside, found by an offset map
    bool secondaryKeys = false; ///< the relationship block names rows by id
    uint32_t layoutHash = 0x1234ABCD;
    std::vector<Field> fields;
    std::vector<Section> sections;
};

/// Where the blocks of a built table are in the file.
struct Places {
    size_t header = 0;     ///< the first number after the magic (and, in WDC5, the version and the schema text)
    size_t fieldInfo = 0;  ///< 24 bytes a field
    size_t pallet = 0;
    size_t common = 0;
    uint32_t recordSize = 0;
    std::vector<size_t> sectionHeaders; ///< WDC5: 40 bytes a section
    std::vector<size_t> records, strings, idList, copies, offsetMap, relationship;
};

std::vector<std::byte> Make(const Table& table, Places* places = nullptr);

/// A table of names: an id and a path a row, as ModelFilePath is laid out.
std::vector<std::byte> MakeNames(const std::vector<std::pair<uint32_t, std::string>>& names, bool wdc5 = false);

/// A file of chunks: each a tag of four letters, written as `reversed` says, a size, and the data.
struct ChunkSpec {
    const char* tag;
    std::vector<std::byte> data;
};
std::vector<std::byte> MakeChunks(const std::vector<ChunkSpec>& chunks, bool reversed = true);

/// Every way of storing a field, with texts, copies and parents; of several sections the second is encrypted.
Table EveryKind(bool wdc5, size_t sections, bool idList);
/// Rows with their texts inside, found by an offset map.
Table TextsInside(bool wdc5);
/// Many narrow fields in four sections, for what a reader does field by field.
Table ManyFields();

/// Small tables of every shape, for a check that starts from them and alters them: several sections, many fields,
/// every way of storing a field, copies, parents, an offset map, both formats.
std::vector<std::pair<std::string, std::vector<std::byte>>> Samples();

} // namespace Built

#endif
