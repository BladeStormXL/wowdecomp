#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class WorldMapAreaRec {
    public:
    int32_t m_ID;
    int32_t m_mapID;
    int32_t m_areaID;
    const char* m_areaName;
    float m_locLeft;
    float m_locRight;
    float m_locTop;
    float m_locBottom;
    int32_t m_displayMapID;
    int32_t m_defaultDungeonFloor;
    int32_t m_parentWorldMapID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldMapArea.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WorldMapAreaRec::m_ID),
            &WorldMapAreaRec::m_mapID,
            &WorldMapAreaRec::m_areaID,
            &WorldMapAreaRec::m_areaName,
            &WorldMapAreaRec::m_locLeft,
            &WorldMapAreaRec::m_locRight,
            &WorldMapAreaRec::m_locTop,
            &WorldMapAreaRec::m_locBottom,
            &WorldMapAreaRec::m_displayMapID,
            &WorldMapAreaRec::m_defaultDungeonFloor,
            &WorldMapAreaRec::m_parentWorldMapID);
    }
};
