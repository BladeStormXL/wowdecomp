#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LanguagesRec {
    public:
    int32_t m_ID;
    const char* m_name_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Languages.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LanguagesRec::m_ID),
            Formats::Localised(&LanguagesRec::m_name_lang));
    }
};
