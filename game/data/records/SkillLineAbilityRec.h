#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SkillLineAbilityRec {
    public:
    int32_t m_ID;
    int32_t m_skillLine;
    int32_t m_spell;
    int32_t m_raceMask;
    int32_t m_classMask;
    int32_t m_excludeRace;
    int32_t m_excludeClass;
    int32_t m_minSkillLineRank;
    int32_t m_supercededBySpell;
    int32_t m_acquireMethod;
    int32_t m_trivialSkillLineRankHigh;
    int32_t m_trivialSkillLineRankLow;
    int32_t m_characterPoints [2];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SkillLineAbility.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SkillLineAbilityRec::m_ID),
            &SkillLineAbilityRec::m_skillLine,
            &SkillLineAbilityRec::m_spell,
            &SkillLineAbilityRec::m_raceMask,
            &SkillLineAbilityRec::m_classMask,
            &SkillLineAbilityRec::m_excludeRace,
            &SkillLineAbilityRec::m_excludeClass,
            &SkillLineAbilityRec::m_minSkillLineRank,
            &SkillLineAbilityRec::m_supercededBySpell,
            &SkillLineAbilityRec::m_acquireMethod,
            &SkillLineAbilityRec::m_trivialSkillLineRankHigh,
            &SkillLineAbilityRec::m_trivialSkillLineRankLow,
            &SkillLineAbilityRec::m_characterPoints);
    }
};
