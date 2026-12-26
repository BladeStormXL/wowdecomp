#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Doodads of a GroundEffectTexture.dbc record.
constexpr int32_t NUM_GROUND_EFFECT_DOODADS = 4;

class GroundEffectTextureRec {
    public:
    int32_t m_ID;
    int32_t m_doodadId [NUM_GROUND_EFFECT_DOODADS];
    int32_t m_doodadWeight [NUM_GROUND_EFFECT_DOODADS];
    int32_t m_density;
    int32_t m_sound;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GroundEffectTexture.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GroundEffectTextureRec::m_ID),
            &GroundEffectTextureRec::m_doodadId,
            &GroundEffectTextureRec::m_doodadWeight,
            &GroundEffectTextureRec::m_density,
            &GroundEffectTextureRec::m_sound);
    }
};
