#pragma once

#include "engine/formats/Bytes.h"

#include <string>
#include <string_view>
#include <vector>

namespace Formats {

/**
 * A table of the 3.3.5 client (WDBC): a header of five numbers, records of one size, then a block of texts a record
 * names by offset. The file is kept and a value is read when it is asked for. Every count of the header is checked
 * once, when the file is opened; a damaged file is refused whole.
 *
 * This reader takes records made of fields of 32 bits only, which is what the tables read through it have. A record
 * with narrower fields is refused, with its numbers.
 */
class StockTable {
    public:
    /// Whether the bytes start as a table of this format.
    static bool Is(Bytes file);

    /// False when the file is refused: the reason then starts with the name of the table. `fields` is the number of
    /// fields the reader of the rows was written for; a file with another one is refused, with both numbers. A file
    /// without records is read whatever its header says of the fields, as the client reads it.
    bool Open(std::vector<std::byte> file, std::string_view name, uint32_t fields, ReadReport& fault);

    uint32_t Rows() const { return this->m_rows; }
    uint32_t Fields() const { return this->m_fields; }
    /// One field of a row, as the file stores it. The caller asks for a row and a field the table has.
    uint32_t Read(uint32_t row, uint32_t field) const { return Load<uint32_t>(Bytes(this->m_file), this->m_recordsAt + static_cast<size_t>(row) * this->m_fields * 4 + static_cast<size_t>(field) * 4); }
    /// The text a field names. False when the field names no text of the file: its offset is outside the block of
    /// texts, or no zero ends the text inside it.
    bool Text(uint32_t row, uint32_t field, std::string_view& text) const;

    private:
    std::vector<std::byte> m_file;
    uint32_t m_rows = 0;
    uint32_t m_fields = 0;
    size_t m_recordsAt = 0;
    size_t m_textsAt = 0;
    size_t m_textsEnd = 0;
};

} // namespace Formats
