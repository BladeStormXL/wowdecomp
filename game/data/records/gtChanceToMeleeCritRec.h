#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtChanceToMeleeCritRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtChanceToMeleeCrit.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtChanceToMeleeCritRec::m_generatedID),
            &gtChanceToMeleeCritRec::m_data);
    }
};
