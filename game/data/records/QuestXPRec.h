#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Difficulty columns of a QuestXP.dbc record.
constexpr int32_t NUM_QUEST_XP_DIFFICULTIES = 10;

class QuestXPRec {
    public:
    int32_t m_id;
    int32_t m_difficulty [NUM_QUEST_XP_DIFFICULTIES];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\QuestXP.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&QuestXPRec::m_id),
            &QuestXPRec::m_difficulty);
    }
};
