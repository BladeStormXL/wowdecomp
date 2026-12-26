#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class FileDataRec {
    public:
    int32_t m_id;
    const char* m_filename;
    const char* m_filepath;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\FileData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&FileDataRec::m_id),
            &FileDataRec::m_filename,
            &FileDataRec::m_filepath);
    }
};
