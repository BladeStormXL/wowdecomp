#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Resistances.dbc flags tested by the client.
enum RESISTANCE_FLAGS : int32_t {
    RESISTANCE_FLAG_NONE     = 0x00000000,
    RESISTANCE_FLAG_PHYSICAL = 0x00000001,
};

class ResistancesRec {
    public:
    int32_t m_ID;
    RESISTANCE_FLAGS m_flags;
    int32_t m_FizzleSoundID;
    const char* m_name_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Resistances.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ResistancesRec::m_ID),
            &ResistancesRec::m_flags,
            &ResistancesRec::m_FizzleSoundID,
            Formats::Localised(&ResistancesRec::m_name_lang));
    }
};
