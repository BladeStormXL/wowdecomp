#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ServerMessagesRec {
    public:
    int32_t m_id;
    const char* m_text;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ServerMessages.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ServerMessagesRec::m_id),
            Formats::Localised(&ServerMessagesRec::m_text));
    }
};
