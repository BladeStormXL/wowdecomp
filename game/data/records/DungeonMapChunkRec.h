#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class DungeonMapChunkRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_wmogroupID;
    int32_t m_dungeonMapID;
    float m_minZ;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DungeonMapChunk.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DungeonMapChunkRec::m_id),
            &DungeonMapChunkRec::m_mapID,
            &DungeonMapChunkRec::m_wmogroupID,
            &DungeonMapChunkRec::m_dungeonMapID,
            &DungeonMapChunkRec::m_minZ);
    }
};
