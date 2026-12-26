#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/sound/Types.h"

class SoundAmbienceRec {
    public:
    int32_t m_id;
    int32_t m_ambienceID [NUM_AMBIENCES];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundAmbience.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundAmbienceRec::m_id),
            &SoundAmbienceRec::m_ambienceID);
    }
};
