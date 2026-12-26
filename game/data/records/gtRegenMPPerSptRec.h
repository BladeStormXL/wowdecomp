#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtRegenMPPerSptRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtRegenMPPerSpt.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtRegenMPPerSptRec::m_generatedID),
            &gtRegenMPPerSptRec::m_data);
    }
};
