#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LockTypeRec {
    public:
    int32_t m_ID;
    const char* m_name_lang;
    const char* m_resourceName_lang;
    const char* m_verb_lang;
    const char* m_cursorName;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LockType.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LockTypeRec::m_ID),
            Formats::Localised(&LockTypeRec::m_name_lang),
            Formats::Localised(&LockTypeRec::m_resourceName_lang),
            Formats::Localised(&LockTypeRec::m_verb_lang),
            &LockTypeRec::m_cursorName);
    }
};
