#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Descriptive 3.3.5 precipitation selectors, distinct from Weather.dbc record IDs.
// PENDING_NONE is only the runtime pending-slot sentinel; SetType rejects it.
enum WEATHER_EFFECT_TYPE : int32_t {
    WEATHER_EFFECT_PENDING_NONE = -1,
    WEATHER_EFFECT_NONE = 0,
    WEATHER_EFFECT_RAIN = 1,
    WEATHER_EFFECT_SNOW = 2,
    WEATHER_EFFECT_SAND = 3,
};

class WeatherRec {
    public:
    int32_t m_id;
    int32_t m_ambienceID;
    int32_t m_effectType; // WEATHER_EFFECT_TYPE; raw carrier retained for native code generation.
    float m_transitionSkyBox;
    float m_effectColor [3];
    const char* m_effectTexture;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Weather.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WeatherRec::m_id),
            &WeatherRec::m_ambienceID,
            &WeatherRec::m_effectType,
            &WeatherRec::m_transitionSkyBox,
            &WeatherRec::m_effectColor,
            &WeatherRec::m_effectTexture);
    }
};
