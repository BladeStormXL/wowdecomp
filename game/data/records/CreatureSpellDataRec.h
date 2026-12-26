#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Spells of a CreatureSpellData.dbc record.
constexpr int32_t NUM_CREATURE_SPELL_DATA_SPELLS = 4;

class CreatureSpellDataRec {
    public:
    int32_t m_id;
    int32_t m_spells [NUM_CREATURE_SPELL_DATA_SPELLS];
    int32_t m_availability [NUM_CREATURE_SPELL_DATA_SPELLS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureSpellData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureSpellDataRec::m_id),
            &CreatureSpellDataRec::m_spells,
            &CreatureSpellDataRec::m_availability);
    }
};
