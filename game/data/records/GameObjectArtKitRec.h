#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Texture variations and attach models of a GameObjectArtKit.dbc record.
constexpr int32_t NUM_GAME_OBJECT_ART_KIT_TEXTURES = 3;
constexpr int32_t NUM_GAME_OBJECT_ART_KIT_MODELS = 4;

class GameObjectArtKitRec {
    public:
    int32_t m_id;
    const char* m_textureVariation [NUM_GAME_OBJECT_ART_KIT_TEXTURES];
    const char* m_attachModel [NUM_GAME_OBJECT_ART_KIT_MODELS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GameObjectArtKit.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GameObjectArtKitRec::m_id),
            &GameObjectArtKitRec::m_textureVariation,
            &GameObjectArtKitRec::m_attachModel);
    }
};
