#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class StableSlotPricesRec {
    public:
    int32_t m_id;
    int32_t m_cost;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\StableSlotPrices.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&StableSlotPricesRec::m_id),
            &StableSlotPricesRec::m_cost);
    }
};
