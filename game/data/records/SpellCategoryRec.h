#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// SpellCategory.dbc IDs used by native cooldown-error grouping (not flag bits).
// Labels for 4 and 11 supplied from the user's 3.3.5 data reference.
enum SPELL_CATEGORY_ID : int32_t {
    SPELL_CATEGORY_ITEM_COMBAT_CONSUMABLE = 4,
    SPELL_CATEGORY_UNKNOWN_9 = 9, // Native potion cooldown message group; exact label unresolved.
    SPELL_CATEGORY_UNKNOWN_10 = 10, // Native food cooldown message group; exact label unresolved.
    SPELL_CATEGORY_ITEM_FOOD = 11,
};

// DBC bit positions 0, 1 and 2, expressed as masks for the native client tests.
enum SPELL_CATEGORY_FLAGS : int32_t {
    SPELL_CATEGORY_FLAG_COOLDOWN_MODIFIES_ITEM = 0x1,
    SPELL_CATEGORY_FLAG_COOLDOWN_IS_GLOBAL = 0x2,
    SPELL_CATEGORY_FLAG_COOLDOWN_EVENT_ON_LEAVE_COMBAT = 0x4,
};

class SpellCategoryRec {
    public:
    int32_t m_id;
    int32_t m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellCategory.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellCategoryRec::m_id),
            &SpellCategoryRec::m_flags);
    }
};
