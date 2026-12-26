#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ItemCondExtCostsRec {
    public:
    int32_t m_id;
    int32_t m_condExtendedCost;
    int32_t m_itemExtendedCostEntry;
    int32_t m_arenaSeason;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemCondExtCosts.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemCondExtCostsRec::m_id),
            &ItemCondExtCostsRec::m_condExtendedCost,
            &ItemCondExtCostsRec::m_itemExtendedCostEntry,
            &ItemCondExtCostsRec::m_arenaSeason);
    }
};
