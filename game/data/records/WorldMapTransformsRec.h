#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class WorldMapTransformsRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    float m_regionMin [2];
    float m_regionMax [2];
    int32_t m_newMapID;
    float m_regionOffset [2];
    int32_t m_newDungeonMapID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldMapTransforms.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WorldMapTransformsRec::m_id),
            &WorldMapTransformsRec::m_mapID,
            &WorldMapTransformsRec::m_regionMin,
            &WorldMapTransformsRec::m_regionMax,
            &WorldMapTransformsRec::m_newMapID,
            &WorldMapTransformsRec::m_regionOffset,
            &WorldMapTransformsRec::m_newDungeonMapID);
    }
};
