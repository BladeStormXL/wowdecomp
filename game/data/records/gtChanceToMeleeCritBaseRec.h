#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtChanceToMeleeCritBaseRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtChanceToMeleeCritBase.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtChanceToMeleeCritBaseRec::m_generatedID),
            &gtChanceToMeleeCritBaseRec::m_data);
    }
};
