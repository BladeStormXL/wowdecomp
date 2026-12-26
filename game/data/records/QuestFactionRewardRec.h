#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Length of QuestFactionRewardRec::m_difficulty, indexed by the quest's reputation reward value.
constexpr int32_t NUM_QUEST_FACTION_REWARD_DIFFICULTIES = 10;

class QuestFactionRewardRec {
    public:
    int32_t m_id;
    int32_t m_difficulty [NUM_QUEST_FACTION_REWARD_DIFFICULTIES];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\QuestFactionReward.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&QuestFactionRewardRec::m_id),
            &QuestFactionRewardRec::m_difficulty);
    }
};
