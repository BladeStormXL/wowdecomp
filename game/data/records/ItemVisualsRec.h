#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Effect slots of an ItemVisuals.dbc record.
constexpr int32_t NUM_ITEM_VISUAL_SLOTS = 5;

class ItemVisualsRec {
    public:
    int32_t m_ID;
    int32_t m_Slot [NUM_ITEM_VISUAL_SLOTS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemVisuals.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemVisualsRec::m_ID),
            &ItemVisualsRec::m_Slot);
    }
};
