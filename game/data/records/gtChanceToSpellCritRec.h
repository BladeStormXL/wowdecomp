#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtChanceToSpellCritRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtChanceToSpellCrit.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtChanceToSpellCritRec::m_generatedID),
            &gtChanceToSpellCritRec::m_data);
    }
};
