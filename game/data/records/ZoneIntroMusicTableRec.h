#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ZoneIntroMusicTableRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_soundID;
    int32_t m_priority;
    int32_t m_minDelayMinutes;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ZoneIntroMusicTable.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ZoneIntroMusicTableRec::m_id),
            &ZoneIntroMusicTableRec::m_name,
            &ZoneIntroMusicTableRec::m_soundID,
            &ZoneIntroMusicTableRec::m_priority,
            &ZoneIntroMusicTableRec::m_minDelayMinutes);
    }
};
