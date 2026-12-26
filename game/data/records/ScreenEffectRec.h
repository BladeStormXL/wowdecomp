#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// ScreenEffect.dbc m_effect, named after the FFX effect CGWorldFrame selects for each.
enum SCREEN_EFFECT_TYPE : int32_t {
    SCREEN_EFFECT_GLOW = 0,
    SCREEN_EFFECT_DEATH = 1,
    SCREEN_EFFECT_NETHER_WORLD = 2,
    SCREEN_EFFECT_SWIRLING_FOG = 3,
};

// ScreenEffect.dbc record IDs the client selects directly, named from their m_name.
enum SCREEN_EFFECT_ID : int32_t {
    SCREEN_EFFECT_ID_NONE = 0, // No record: restores the default glow effect.
    SCREEN_EFFECT_ID_GHOST = 1, // "Ghost Screen Effect"
    SCREEN_EFFECT_ID_INVIS = 81, // "Invis Screen Effect"
};

class ScreenEffectRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_effect; // SCREEN_EFFECT_TYPE
    int32_t m_param [4];
    int32_t m_lightParamsID;
    int32_t m_soundAmbienceID;
    int32_t m_zoneMusicID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ScreenEffect.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ScreenEffectRec::m_id),
            &ScreenEffectRec::m_name,
            &ScreenEffectRec::m_effect,
            &ScreenEffectRec::m_param,
            &ScreenEffectRec::m_lightParamsID,
            &ScreenEffectRec::m_soundAmbienceID,
            &ScreenEffectRec::m_zoneMusicID);
    }
};
