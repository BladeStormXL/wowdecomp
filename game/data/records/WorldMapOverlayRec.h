#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Areas of a WorldMapOverlay.dbc record.
constexpr int32_t NUM_WORLD_MAP_OVERLAY_AREAS = 4;

class WorldMapOverlayRec {
    public:
    int32_t m_id;
    int32_t m_mapAreaID;
    int32_t m_areaID [NUM_WORLD_MAP_OVERLAY_AREAS];
    int32_t m_mapPointX;
    int32_t m_mapPointY;
    const char* m_textureName;
    int32_t m_textureWidth;
    int32_t m_textureHeight;
    int32_t m_offsetX;
    int32_t m_offsetY;
    int32_t m_hitRectTop;
    int32_t m_hitRectLeft;
    int32_t m_hitRectBottom;
    int32_t m_hitRectRight;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldMapOverlay.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WorldMapOverlayRec::m_id),
            &WorldMapOverlayRec::m_mapAreaID,
            &WorldMapOverlayRec::m_areaID,
            &WorldMapOverlayRec::m_mapPointX,
            &WorldMapOverlayRec::m_mapPointY,
            &WorldMapOverlayRec::m_textureName,
            &WorldMapOverlayRec::m_textureWidth,
            &WorldMapOverlayRec::m_textureHeight,
            &WorldMapOverlayRec::m_offsetX,
            &WorldMapOverlayRec::m_offsetY,
            &WorldMapOverlayRec::m_hitRectTop,
            &WorldMapOverlayRec::m_hitRectLeft,
            &WorldMapOverlayRec::m_hitRectBottom,
            &WorldMapOverlayRec::m_hitRectRight);
    }
};
