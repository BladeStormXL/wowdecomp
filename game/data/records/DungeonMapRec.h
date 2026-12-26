#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "engine/math/CRange.h"

class DungeonMapRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_floorIndex;
    CRange m_boundsX;
    CRange m_boundsY;
    int32_t m_parentWorldMapID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DungeonMap.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DungeonMapRec::m_id),
            &DungeonMapRec::m_mapID,
            &DungeonMapRec::m_floorIndex,
            &DungeonMapRec::m_boundsX,
            &DungeonMapRec::m_boundsY,
            &DungeonMapRec::m_parentWorldMapID);
    }
};
