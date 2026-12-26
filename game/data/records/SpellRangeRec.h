#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum SPELL_RANGE_FLAGS : int32_t {
    SPELL_RANGE_FLAG_MELEE = 0x1,
    SPELL_RANGE_FLAG_RANGED = 0x2,
};

class SpellRangeRec {
    public:
    int32_t m_ID;
    float m_rangeMin [2];
    float m_rangeMax [2];
    int32_t m_flags;
    const char* m_displayName_lang;
    const char* m_displayNameShort_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellRange.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellRangeRec::m_ID),
            &SpellRangeRec::m_rangeMin,
            &SpellRangeRec::m_rangeMax,
            &SpellRangeRec::m_flags,
            Formats::Localised(&SpellRangeRec::m_displayName_lang),
            Formats::Localised(&SpellRangeRec::m_displayNameShort_lang));
    }
};
