#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include <windows.h>

// SkillLineCategory.dbc rows the client tests directly.
enum SKILL_LINE_CATEGORY_ID : int32_t {
    SKILL_LINE_CATEGORY_SECONDARY_SKILLS = 9,
    SKILL_LINE_CATEGORY_PROFESSIONS = 11,
};

// SkillLine.dbc rows the client tests directly, named after m_displayName_lang.
enum SKILL_LINE_ID : int32_t {
    SKILL_LINE_COMPANIONS = 778,
};

class SkillLineRec {
    public:
    int32_t m_ID;
    int32_t m_categoryID;
    int32_t m_skillCostsID;
    const char* m_displayName_lang;
    const char* m_description;
    int32_t m_spellIconID;
    const char* m_alternateVerb;
    BOOL m_canLink;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SkillLine.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SkillLineRec::m_ID),
            &SkillLineRec::m_categoryID,
            &SkillLineRec::m_skillCostsID,
            Formats::Localised(&SkillLineRec::m_displayName_lang),
            Formats::Localised(&SkillLineRec::m_description),
            &SkillLineRec::m_spellIconID,
            Formats::Localised(&SkillLineRec::m_alternateVerb),
            &SkillLineRec::m_canLink);
    }
};
