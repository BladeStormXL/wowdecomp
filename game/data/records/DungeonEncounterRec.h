#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class DungeonEncounterRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_difficulty;
    int32_t m_orderIndex;
    int32_t m_bit;
    const char* m_name;
    int32_t m_spellIconID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DungeonEncounter.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DungeonEncounterRec::m_id),
            &DungeonEncounterRec::m_mapID,
            &DungeonEncounterRec::m_difficulty,
            &DungeonEncounterRec::m_orderIndex,
            &DungeonEncounterRec::m_bit,
            Formats::Localised(&DungeonEncounterRec::m_name),
            &DungeonEncounterRec::m_spellIconID);
    }
};
