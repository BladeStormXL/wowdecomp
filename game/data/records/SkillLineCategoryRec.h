#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SkillLineCategoryRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_sortIndex;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SkillLineCategory.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SkillLineCategoryRec::m_id),
            Formats::Localised(&SkillLineCategoryRec::m_name),
            &SkillLineCategoryRec::m_sortIndex);
    }
};
