#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SoundEmittersRec {
    public:
    int32_t m_id;
    float m_position [3];
    float m_direction [3];
    int32_t m_soundEntryAdvancedID;
    int32_t m_mapID;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundEmitters.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundEmittersRec::m_id),
            &SoundEmittersRec::m_position,
            &SoundEmittersRec::m_direction,
            &SoundEmittersRec::m_soundEntryAdvancedID,
            &SoundEmittersRec::m_mapID,
            &SoundEmittersRec::m_name);
    }
};
