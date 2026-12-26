#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// SpellIcon.dbc record IDs the client selects directly, named from their texture file.
enum SPELL_ICON_ID : int32_t {
    SPELL_ICON_ID_SACRIFICIAL_SHIELD = 693, // "Interface\Icons\Spell_Shadow_SacrificialShield"
};

class SpellIconRec {
    public:
    int32_t m_ID;
    const char* m_textureFilename;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellIcon.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellIconRec::m_ID),
            &SpellIconRec::m_textureFilename);
    }
};
