#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellFocusObjectRec {
    public:
    int32_t m_ID;
    const char* m_name_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellFocusObject.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellFocusObjectRec::m_ID),
            Formats::Localised(&SpellFocusObjectRec::m_name_lang));
    }
};
