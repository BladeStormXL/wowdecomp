#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Achievement_Category.dbc rows the client tests directly.
enum ACHIEVEMENT_CATEGORY_ID : int32_t {
    // Lua-only pseudo categories: every achievement, every statistic.
    ACHIEVEMENT_CATEGORY_ALL_STATISTICS = -2,
    ACHIEVEMENT_CATEGORY_ALL_ACHIEVEMENTS = -1,
    // Root of the statistics tree (DBC name "Statistics").
    ACHIEVEMENT_CATEGORY_STATISTICS = 1,
    // FrameXML FEAT_OF_STRENGTH_ID.
    ACHIEVEMENT_CATEGORY_FEATS_OF_STRENGTH = 81,
};

class Achievement_CategoryRec {
    public:
    int32_t m_id;
    int32_t m_parent;
    const char* m_name;
    int32_t m_uiOrder;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Achievement_Category.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&Achievement_CategoryRec::m_id),
            &Achievement_CategoryRec::m_parent,
            Formats::Localised(&Achievement_CategoryRec::m_name),
            &Achievement_CategoryRec::m_uiOrder);
    }
};
