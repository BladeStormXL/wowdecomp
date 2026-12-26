#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpamMessagesRec {
    public:
    int32_t m_id;
    const char* m_text;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpamMessages.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpamMessagesRec::m_id),
            &SpamMessagesRec::m_text);
    }
};
