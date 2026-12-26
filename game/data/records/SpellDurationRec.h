#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellDurationRec {
    public:
    int32_t m_ID;
    int32_t m_duration;
    int32_t m_durationPerLevel;
    int32_t m_maxDuration;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellDuration.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellDurationRec::m_ID),
            &SpellDurationRec::m_duration,
            &SpellDurationRec::m_durationPerLevel,
            &SpellDurationRec::m_maxDuration);
    }
};
