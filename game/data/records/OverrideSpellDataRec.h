#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Permissions that remain available while an OverrideSpellData record is active.
enum OVERRIDE_SPELL_DATA_FLAGS : int32_t {
    OVERRIDE_SPELL_DATA_FLAG_ALLOW_ITEMS = 0x1,
    // Native action-bar validation gates both attack and ranged-attack actions.
    OVERRIDE_SPELL_DATA_FLAG_ALLOW_ATTACKS = 0x2,
    OVERRIDE_SPELL_DATA_FLAG_ALLOW_NON_OVERRIDE_SPELLS = 0x4,
};

// Spell columns per OverrideSpellData.dbc record.
static const uint32_t MAX_OVERRIDE_SPELLS = 10;

class OverrideSpellDataRec {
    public:
    int32_t m_id;
    int32_t m_spells [MAX_OVERRIDE_SPELLS];
    int32_t m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\OverrideSpellData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&OverrideSpellDataRec::m_id),
            &OverrideSpellDataRec::m_spells,
            &OverrideSpellDataRec::m_flags);
    }
};
