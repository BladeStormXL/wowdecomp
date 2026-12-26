#include "engine/formats/tables/StockRows.h"

#include <cstdio>

namespace Formats {

namespace {

constexpr uint32_t MAGIC_WDBC = 0x43424457; // "WDBC"
constexpr size_t HEADER_SIZE = 20;

} // namespace

bool OpenStock(Bytes file, std::string_view name, StockShape shape, StockParts& parts, ReadReport& fault) {
    parts = {};
    const std::string table(name);
    // The header, one number after the other: a file that ends inside it is refused for the first one it lacks.
    const auto lacks = [&](size_t at) { return !Fits(file.size(), at, sizeof(uint32_t)); };
    if (lacks(0)) {
        return fault.Refuse("Unable to read signature from " + table, 0);
    }
    if (const uint32_t signature = Load<uint32_t>(file); signature != MAGIC_WDBC) {
        char number[16];
        std::snprintf(number, sizeof(number), "0x%x", signature);
        return fault.Refuse(std::string("Invalid signature ") + number + " from " + table, 0);
    }
    if (lacks(4)) {
        return fault.Refuse("Unable to read record count from " + table, 4);
    }
    const uint32_t rows = Load<uint32_t>(file, 4);
    if (rows == 0) {
        return true;
    }
    if (lacks(8)) {
        return fault.Refuse("Unable to read column count from " + table, 8);
    }
    if (const uint32_t columns = Load<uint32_t>(file, 8); columns != shape.columns) {
        return fault.Refuse(table + " has wrong number of columns (found " + std::to_string(columns) + ", expected " + std::to_string(shape.columns) + ")", 8);
    }
    if (lacks(12)) {
        return fault.Refuse("Unable to read row size from " + table, 12);
    }
    if (const uint32_t rowSize = Load<uint32_t>(file, 12); rowSize != shape.rowSize) {
        return fault.Refuse(table + " has wrong row size (found " + std::to_string(rowSize) + ", expected " + std::to_string(shape.rowSize) + ")", 12);
    }
    if (lacks(16)) {
        return fault.Refuse("Unable to read string size from " + table, 16);
    }
    const uint64_t recordsSize = static_cast<uint64_t>(rows) * shape.rowSize;
    const uint32_t textsSize = Load<uint32_t>(file, 16);
    if (!Fits(file.size(), HEADER_SIZE, recordsSize) || !Fits(file.size(), HEADER_SIZE + recordsSize, textsSize)) {
        return fault.Refuse(table + ": Cannot read string table", file.size());
    }
    parts.rows = rows;
    parts.records = file.subspan(HEADER_SIZE, static_cast<size_t>(recordsSize));
    parts.texts = file.subspan(HEADER_SIZE + static_cast<size_t>(recordsSize), textsSize);
    return true;
}

} // namespace Formats
