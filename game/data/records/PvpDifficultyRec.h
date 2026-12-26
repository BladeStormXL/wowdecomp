#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class PvpDifficultyRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_rangeIndex;
    int32_t m_minLevel;
    int32_t m_maxLevel;
    int32_t m_difficulty;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\PvpDifficulty.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&PvpDifficultyRec::m_id),
            &PvpDifficultyRec::m_mapID,
            &PvpDifficultyRec::m_rangeIndex,
            &PvpDifficultyRec::m_minLevel,
            &PvpDifficultyRec::m_maxLevel,
            &PvpDifficultyRec::m_difficulty);
    }
};
