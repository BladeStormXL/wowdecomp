#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Array lengths of TalentRec::m_spellRank and m_prereqTalent/m_prereqRank.
constexpr int32_t MAX_TALENT_RANKS = 9;
constexpr int32_t MAX_TALENT_PREREQS = 3;

// Talent.dbc flags tested by the client.
enum TALENT_FLAGS : int32_t {
    TALENT_FLAG_NONE        = 0x00000000,
    // GetTalentInfo isExceptional.
    TALENT_FLAG_EXCEPTIONAL = 0x00000001,
};

class TalentRec {
    public:
    int32_t m_id;
    int32_t m_tabID;
    int32_t m_tierID;
    int32_t m_columnIndex;
    int32_t m_spellRank [MAX_TALENT_RANKS];
    int32_t m_prereqTalent [MAX_TALENT_PREREQS];
    int32_t m_prereqRank [MAX_TALENT_PREREQS];
    int32_t m_flags; // TALENT_FLAGS
    int32_t m_requiredSpellID;
    int32_t m_categoryMask [2];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Talent.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TalentRec::m_id),
            &TalentRec::m_tabID,
            &TalentRec::m_tierID,
            &TalentRec::m_columnIndex,
            &TalentRec::m_spellRank,
            &TalentRec::m_prereqTalent,
            &TalentRec::m_prereqRank,
            &TalentRec::m_flags,
            &TalentRec::m_requiredSpellID,
            &TalentRec::m_categoryMask);
    }
};
