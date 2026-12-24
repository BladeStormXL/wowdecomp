#include "engine/formats/tables/StockTable.h"

namespace Formats {

namespace {

constexpr uint32_t MAGIC_WDBC = 0x43424457; // "WDBC"
constexpr size_t HEADER_SIZE = 20;

} // namespace

bool StockTable::Is(Bytes file) {
    return file.size() >= 4 && Load<uint32_t>(file) == MAGIC_WDBC;
}

bool StockTable::Open(std::vector<std::byte> file, std::string_view name, uint32_t fields, ReadReport& fault) {
    *this = StockTable();
    const std::string table(name);
    const Bytes bytes(file);
    if (!Is(bytes)) {
        return fault.Refuse(table + ": the file does not start as a table of the 3.3.5 client", 0);
    }
    if (bytes.size() < HEADER_SIZE) {
        return fault.Refuse(table + ": the file is shorter than its header", bytes.size());
    }
    const uint32_t records = Load<uint32_t>(bytes, 4);
    const uint32_t fileFields = Load<uint32_t>(bytes, 8);
    const uint32_t recordSize = Load<uint32_t>(bytes, 12);
    const uint32_t textsSize = Load<uint32_t>(bytes, 16);
    if (records == 0) {
        this->m_file = std::move(file);
        this->m_fields = fields;
        this->m_recordsAt = this->m_textsAt = this->m_textsEnd = HEADER_SIZE;
        return true;
    }
    if (fileFields != fields) {
        return fault.Refuse(table + ": the file has " + std::to_string(fileFields) + " fields, and its rows are read as " + std::to_string(fields), 8);
    }
    if (recordSize != static_cast<uint64_t>(fields) * 4) {
        return fault.Refuse(table + ": a record of " + std::to_string(recordSize) + " bytes for " + std::to_string(fields) + " fields, and this reader takes fields of 32 bits", 12);
    }
    const uint64_t recordsSize = static_cast<uint64_t>(records) * recordSize;
    if (!Fits(bytes.size(), HEADER_SIZE, recordsSize)) {
        return fault.Refuse(table + ": " + std::to_string(records) + " records of " + std::to_string(recordSize) + " bytes do not fit in the file", 4);
    }
    const size_t textsAt = HEADER_SIZE + static_cast<size_t>(recordsSize);
    if (!Fits(bytes.size(), textsAt, textsSize)) {
        return fault.Refuse(table + ": a block of texts of " + std::to_string(textsSize) + " bytes does not fit in the file", 16);
    }
    this->m_file = std::move(file);
    this->m_rows = records;
    this->m_fields = fields;
    this->m_recordsAt = HEADER_SIZE;
    this->m_textsAt = textsAt;
    this->m_textsEnd = textsAt + textsSize;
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
