#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// TerrainType.dbc flags tested by the client.
enum TERRAIN_TYPE_FLAGS : int32_t {
    TERRAIN_TYPE_FLAG_NONE = 0x0,
    // CMap::NewFootprint only places footprints on terrain types with this flag.
    TERRAIN_TYPE_FLAG_FOOTPRINTS = 0x1,
};

class TerrainTypeRec {
    public:
    int32_t m_TerrainID;
    const char* m_TerrainDesc;
    int32_t m_FootstepSprayRun;
    int32_t m_FootstepSprayWalk;
    int32_t m_SoundID;
    int32_t m_flags; // TERRAIN_TYPE_FLAGS
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TerrainType.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&TerrainTypeRec::m_generatedID),
            &TerrainTypeRec::m_TerrainID,
            &TerrainTypeRec::m_TerrainDesc,
            &TerrainTypeRec::m_FootstepSprayRun,
            &TerrainTypeRec::m_FootstepSprayWalk,
            &TerrainTypeRec::m_SoundID,
            &TerrainTypeRec::m_flags);
    }
};
