#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GameTipsRec {
    public:
    int32_t m_id;
    const char* m_text;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GameTips.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GameTipsRec::m_id),
            Formats::Localised(&GameTipsRec::m_text));
    }
};
