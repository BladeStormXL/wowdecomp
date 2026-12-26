#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// ItemLimitCategory.dbc flags tested by the client.
enum ITEM_LIMIT_CATEGORY_FLAGS : int32_t {
    ITEM_LIMIT_CATEGORY_FLAG_NONE     = 0x00000000,
    // Tooltip uses ITEM_LIMIT_CATEGORY_MULTIPLE instead of ITEM_LIMIT_CATEGORY.
    ITEM_LIMIT_CATEGORY_FLAG_MULTIPLE = 0x00000001,
};

class ItemLimitCategoryRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_quantity;
    int32_t m_flags; // ITEM_LIMIT_CATEGORY_FLAGS

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemLimitCategory.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemLimitCategoryRec::m_id),
            Formats::Localised(&ItemLimitCategoryRec::m_name),
            &ItemLimitCategoryRec::m_quantity,
            &ItemLimitCategoryRec::m_flags);
    }
};
