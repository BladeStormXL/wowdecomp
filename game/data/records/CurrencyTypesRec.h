#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CurrencyTypesRec {
    public:
    int32_t m_id;
    int32_t m_itemID;
    int32_t m_categoryID;
    int32_t m_bitIndex;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CurrencyTypes.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CurrencyTypesRec::m_id),
            &CurrencyTypesRec::m_itemID,
            &CurrencyTypesRec::m_categoryID,
            &CurrencyTypesRec::m_bitIndex);
    }
};
