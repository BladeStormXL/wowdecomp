#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Sounds of a GameObjectDisplayInfo.dbc record.
constexpr int32_t NUM_GAME_OBJECT_DISPLAY_SOUNDS = 10;

class GameObjectDisplayInfoRec {
    public:
    int32_t m_ID;
    const char* m_modelName;
    int32_t m_Sound [NUM_GAME_OBJECT_DISPLAY_SOUNDS];
    float m_geoBoxMin [3];
    float m_geoBoxMax [3];
    int32_t m_objectEffectPackageID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GameObjectDisplayInfo.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GameObjectDisplayInfoRec::m_ID),
            &GameObjectDisplayInfoRec::m_modelName,
            &GameObjectDisplayInfoRec::m_Sound,
            &GameObjectDisplayInfoRec::m_geoBoxMin,
            &GameObjectDisplayInfoRec::m_geoBoxMax,
            &GameObjectDisplayInfoRec::m_objectEffectPackageID);
    }
};
