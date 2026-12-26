#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Sounds of an ItemGroupSounds.dbc record.
constexpr int32_t NUM_ITEM_GROUP_SOUNDS = 4;

class ItemGroupSoundsRec {
    public:
    int32_t m_ID;
    int32_t m_sound [NUM_ITEM_GROUP_SOUNDS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemGroupSounds.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemGroupSoundsRec::m_ID),
            &ItemGroupSoundsRec::m_sound);
    }
};
