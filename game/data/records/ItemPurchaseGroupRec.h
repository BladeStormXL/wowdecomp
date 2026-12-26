#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Items of an ItemPurchaseGroup.dbc record.
constexpr int32_t NUM_ITEM_PURCHASE_GROUP_ITEMS = 8;

class ItemPurchaseGroupRec {
    public:
    int32_t m_id;
    int32_t m_itemID [NUM_ITEM_PURCHASE_GROUP_ITEMS];
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemPurchaseGroup.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemPurchaseGroupRec::m_id),
            &ItemPurchaseGroupRec::m_itemID,
            Formats::Localised(&ItemPurchaseGroupRec::m_name));
    }
};
