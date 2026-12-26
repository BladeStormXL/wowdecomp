#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ChatProfanityRec {
    public:
    int32_t m_id;
    const char* m_text;
    int32_t m_language;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ChatProfanity.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ChatProfanityRec::m_id),
            &ChatProfanityRec::m_text,
            &ChatProfanityRec::m_language);
    }
};
