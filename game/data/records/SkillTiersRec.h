#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Tiers of a SkillTiers.dbc record.
constexpr int32_t NUM_SKILL_TIERS = 16;

class SkillTiersRec {
    public:
    int32_t m_id;
    int32_t m_cost [NUM_SKILL_TIERS];
    int32_t m_value [NUM_SKILL_TIERS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SkillTiers.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SkillTiersRec::m_id),
            &SkillTiersRec::m_cost,
            &SkillTiersRec::m_value);
    }
};
