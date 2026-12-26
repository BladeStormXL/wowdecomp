#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// CreatureType.dbc flags tested by the client.
enum CREATURE_TYPE_REC_FLAGS : int32_t {
    CREATURE_TYPE_REC_FLAG_NONE          = 0x00000000,
    // Skipped by nearest/directional target selection.
    CREATURE_TYPE_REC_FLAG_NO_TAB_TARGET = 0x00000001,
};

class CreatureTypeRec {
    public:
    int32_t m_ID;
    const char* m_name_lang;
    CREATURE_TYPE_REC_FLAGS m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureType.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureTypeRec::m_ID),
            Formats::Localised(&CreatureTypeRec::m_name_lang),
            &CreatureTypeRec::m_flags);
    }
};
