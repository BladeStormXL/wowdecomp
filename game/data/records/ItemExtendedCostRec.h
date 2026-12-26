#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Required-item columns per ItemExtendedCost.dbc record.
static const uint32_t MAX_ITEM_EXTENDED_COST_ITEMS = 5;

class ItemExtendedCostRec {
    public:
    int32_t m_id;
    int32_t m_honorPoints;
    int32_t m_arenaPoints;
    int32_t m_arenaBracket;
    int32_t m_itemID [MAX_ITEM_EXTENDED_COST_ITEMS];
    int32_t m_itemCount [MAX_ITEM_EXTENDED_COST_ITEMS];
    int32_t m_requiredArenaRating;
    int32_t m_itemPurchaseGroup;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemExtendedCost.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemExtendedCostRec::m_id),
            &ItemExtendedCostRec::m_honorPoints,
            &ItemExtendedCostRec::m_arenaPoints,
            &ItemExtendedCostRec::m_arenaBracket,
            &ItemExtendedCostRec::m_itemID,
            &ItemExtendedCostRec::m_itemCount,
            &ItemExtendedCostRec::m_requiredArenaRating,
            &ItemExtendedCostRec::m_itemPurchaseGroup);
    }
};
