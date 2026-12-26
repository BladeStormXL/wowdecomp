#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CharBaseInfoRec {
    public:
    int8_t m_raceID;
    int8_t m_classID;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CharBaseInfo.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&CharBaseInfoRec::m_generatedID),
            &CharBaseInfoRec::m_raceID,
            &CharBaseInfoRec::m_classID);
    }
};
