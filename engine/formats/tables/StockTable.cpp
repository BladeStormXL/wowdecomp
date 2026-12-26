#include "engine/formats/tables/StockTable.h"

#include "engine/formats/tables/StockRows.h"

namespace Formats {

namespace {

constexpr uint32_t MAGIC_WDBC = 0x43424457; // "WDBC"

} // namespace

bool StockTable::Is(Bytes file) {
    return file.size() >= 4 && Load<uint32_t>(file) == MAGIC_WDBC;
}

bool StockTable::Open(std::vector<std::byte> file, std::string_view name, uint32_t fields, ReadReport& fault) {
    *this = StockTable();
    StockParts parts;
    if (!OpenStock(file, name, { fields, fields * 4 }, parts, fault)) {
        return false;
    }
    this->m_rows = parts.rows;
    this->m_fields = fields;
    if (parts.rows != 0) {
        this->m_recordsAt = static_cast<size_t>(PlaceIn(file, parts.records));
        this->m_textsAt = this->m_recordsAt + parts.records.size();
        this->m_textsEnd = this->m_textsAt + parts.texts.size();
    }
    this->m_file = std::move(file);
    return true;
}

bool StockTable::Text(uint32_t row, uint32_t field, std::string_view& text) const {
    const uint32_t offset = this->Read(row, field);
    if (offset >= this->m_textsEnd - this->m_textsAt) {
        return false;
    }
    return TextUntilZero(Bytes(this->m_file), this->m_textsAt + offset, this->m_textsEnd, text);
}

} // namespace Formats
