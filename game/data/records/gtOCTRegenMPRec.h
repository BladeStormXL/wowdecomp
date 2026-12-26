#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtOCTRegenMPRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtOCTRegenMP.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtOCTRegenMPRec::m_generatedID),
            &gtOCTRegenMPRec::m_data);
    }
};
