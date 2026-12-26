#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ItemVisualEffectsRec {
    public:
    int32_t m_ID;
    const char* m_Model; // max 259 bytes: strcpy into a 260-byte path

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemVisualEffects.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemVisualEffectsRec::m_ID),
            &ItemVisualEffectsRec::m_Model);
    }
};
