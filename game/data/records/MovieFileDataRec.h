#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class MovieFileDataRec {
    public:
    int32_t m_id;
    int32_t m_resolution;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\MovieFileData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&MovieFileDataRec::m_id),
            &MovieFileDataRec::m_resolution);
    }
};
