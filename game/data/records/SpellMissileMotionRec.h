#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellMissileMotionRec {
    public:
    int32_t m_id;
    const char* m_name;
    const char* m_scriptBody;
    int32_t m_flags;
    int32_t m_missileCount;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellMissileMotion.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellMissileMotionRec::m_id),
            &SpellMissileMotionRec::m_name,
            &SpellMissileMotionRec::m_scriptBody,
            &SpellMissileMotionRec::m_flags,
            &SpellMissileMotionRec::m_missileCount);
    }
};
