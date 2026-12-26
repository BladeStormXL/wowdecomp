#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtOCTRegenHPRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtOCTRegenHP.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtOCTRegenHPRec::m_generatedID),
            &gtOCTRegenHPRec::m_data);
    }
};
