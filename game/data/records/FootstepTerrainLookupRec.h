#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class FootstepTerrainLookupRec {
    public:
    int32_t m_ID;
    int32_t m_CreatureFootstepID;
    int32_t m_TerrainSoundID;
    int32_t m_SoundID;
    int32_t m_SoundIDSplash;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\FootstepTerrainLookup.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&FootstepTerrainLookupRec::m_ID),
            &FootstepTerrainLookupRec::m_CreatureFootstepID,
            &FootstepTerrainLookupRec::m_TerrainSoundID,
            &FootstepTerrainLookupRec::m_SoundID,
            &FootstepTerrainLookupRec::m_SoundIDSplash);
    }
};
