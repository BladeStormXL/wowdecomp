#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class BankBagSlotPricesRec {
    public:
    int32_t m_ID;
    int32_t m_Cost;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\BankBagSlotPrices.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&BankBagSlotPricesRec::m_ID),
            &BankBagSlotPricesRec::m_Cost);
    }
};
