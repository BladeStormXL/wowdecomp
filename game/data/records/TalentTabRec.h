#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TalentTabRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_spellIconID;
    int32_t m_raceMask;
    int32_t m_classMask;
    int32_t m_categoryEnumID;
    int32_t m_orderIndex;
    const char* m_backgroundFile;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TalentTab.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TalentTabRec::m_id),
            Formats::Localised(&TalentTabRec::m_name),
            &TalentTabRec::m_spellIconID,
            &TalentTabRec::m_raceMask,
            &TalentTabRec::m_classMask,
            &TalentTabRec::m_categoryEnumID,
            &TalentTabRec::m_orderIndex,
            &TalentTabRec::m_backgroundFile);
    }
};
