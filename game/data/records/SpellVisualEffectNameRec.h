#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellVisualEffectNameRec {
    public:
    int32_t m_ID;
    const char* m_name;
    const char* m_fileName; // max 259 bytes: strcpy into a 260-byte path
    float m_areaEffectSize;
    float m_scale;
    float m_minAllowedScale;
    float m_maxAllowedScale;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellVisualEffectName.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellVisualEffectNameRec::m_ID),
            &SpellVisualEffectNameRec::m_name,
            &SpellVisualEffectNameRec::m_fileName,
            &SpellVisualEffectNameRec::m_areaEffectSize,
            &SpellVisualEffectNameRec::m_scale,
            &SpellVisualEffectNameRec::m_minAllowedScale,
            &SpellVisualEffectNameRec::m_maxAllowedScale);
    }
};
