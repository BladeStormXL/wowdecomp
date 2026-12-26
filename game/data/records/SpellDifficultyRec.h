#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/data/records/MapDifficultyRec.h"

class SpellDifficultyRec {
    public:
    int32_t m_id;
    int32_t m_difficultySpellID [NUM_MAP_DIFFICULTIES];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellDifficulty.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellDifficultyRec::m_id),
            &SpellDifficultyRec::m_difficultySpellID);
    }
};
