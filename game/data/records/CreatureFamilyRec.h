#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Skill lines of a CreatureFamily.dbc record.
constexpr int32_t NUM_CREATURE_FAMILY_SKILL_LINES = 2;

class CreatureFamilyRec {
    public:
    int32_t m_ID;
    float m_minScale;
    int32_t m_minScaleLevel;
    float m_maxScale;
    int32_t m_maxScaleLevel;
    int32_t m_skillLine [NUM_CREATURE_FAMILY_SKILL_LINES];
    int32_t m_petFoodMask;
    int32_t m_petTalentType;
    int32_t m_categoryEnumID;
    const char* m_name;
    const char* m_iconFile;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureFamily.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureFamilyRec::m_ID),
            &CreatureFamilyRec::m_minScale,
            &CreatureFamilyRec::m_minScaleLevel,
            &CreatureFamilyRec::m_maxScale,
            &CreatureFamilyRec::m_maxScaleLevel,
            &CreatureFamilyRec::m_skillLine,
            &CreatureFamilyRec::m_petFoodMask,
            &CreatureFamilyRec::m_petTalentType,
            &CreatureFamilyRec::m_categoryEnumID,
            Formats::Localised(&CreatureFamilyRec::m_name),
            &CreatureFamilyRec::m_iconFile);
    }
};
