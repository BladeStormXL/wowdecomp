#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class DeathThudLookupsRec {
    public:
    int32_t m_ID;
    int32_t m_SizeClass;
    int32_t m_TerrainTypeSoundID;
    int32_t m_SoundEntryID;
    int32_t m_SoundEntryIDWater;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DeathThudLookups.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DeathThudLookupsRec::m_ID),
            &DeathThudLookupsRec::m_SizeClass,
            &DeathThudLookupsRec::m_TerrainTypeSoundID,
            &DeathThudLookupsRec::m_SoundEntryID,
            &DeathThudLookupsRec::m_SoundEntryIDWater);
    }
};
