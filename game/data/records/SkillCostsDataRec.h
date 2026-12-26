#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SkillCostsDataRec {
    public:
    int32_t m_id;
    int32_t m_skillCostsID;
    int32_t m_cost [3];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SkillCostsData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SkillCostsDataRec::m_id),
            &SkillCostsDataRec::m_skillCostsID,
            &SkillCostsDataRec::m_cost);
    }
};
