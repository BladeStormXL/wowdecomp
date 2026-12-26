#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class WorldMapContinentRec {
    public:
    int32_t m_ID;
    int32_t m_mapID;
    int32_t m_leftBoundary;
    int32_t m_rightBoundary;
    int32_t m_topBoundary;
    int32_t m_bottomBoundary;
    float m_continentOffset [2];
    float m_scale;
    float m_taxiMin [2];
    float m_taxiMax [2];
    int32_t m_worldMapID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldMapContinent.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WorldMapContinentRec::m_ID),
            &WorldMapContinentRec::m_mapID,
            &WorldMapContinentRec::m_leftBoundary,
            &WorldMapContinentRec::m_rightBoundary,
            &WorldMapContinentRec::m_topBoundary,
            &WorldMapContinentRec::m_bottomBoundary,
            &WorldMapContinentRec::m_continentOffset,
            &WorldMapContinentRec::m_scale,
            &WorldMapContinentRec::m_taxiMin,
            &WorldMapContinentRec::m_taxiMax,
            &WorldMapContinentRec::m_worldMapID);
    }
};
