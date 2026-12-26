#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TerrainTypeSoundsRec {
    public:
    int32_t m_ID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TerrainTypeSounds.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TerrainTypeSoundsRec::m_ID));
    }
};
