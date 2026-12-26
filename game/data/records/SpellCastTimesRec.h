#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellCastTimesRec {
    public:
    int32_t m_ID;
    int32_t m_base;
    int32_t m_perLevel;
    int32_t m_minimum;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellCastTimes.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellCastTimesRec::m_ID),
            &SpellCastTimesRec::m_base,
            &SpellCastTimesRec::m_perLevel,
            &SpellCastTimesRec::m_minimum);
    }
};
