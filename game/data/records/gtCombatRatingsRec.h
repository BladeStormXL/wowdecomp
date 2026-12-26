#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtCombatRatingsRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtCombatRatings.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtCombatRatingsRec::m_generatedID),
            &gtCombatRatingsRec::m_data);
    }
};
