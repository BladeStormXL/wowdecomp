#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellEffectCameraShakesRec {
    public:
    int32_t m_ID;
    int32_t m_CameraShake [3];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellEffectCameraShakes.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellEffectCameraShakesRec::m_ID),
            &SpellEffectCameraShakesRec::m_CameraShake);
    }
};
