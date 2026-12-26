#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/sound/Types.h"

class ZoneMusicRec {
    public:
    int32_t m_ID;
    const char* m_setName;
    int32_t m_SilenceIntervalMin [NUM_AMBIENCES];
    int32_t m_SilenceIntervalMax [NUM_AMBIENCES];
    int32_t m_Sounds [NUM_AMBIENCES];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ZoneMusic.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ZoneMusicRec::m_ID),
            &ZoneMusicRec::m_setName,
            &ZoneMusicRec::m_SilenceIntervalMin,
            &ZoneMusicRec::m_SilenceIntervalMax,
            &ZoneMusicRec::m_Sounds);
    }
};
