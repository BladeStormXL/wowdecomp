#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class QuestInfoRec {
    public:
    int32_t m_ID;
    const char* m_InfoName_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\QuestInfo.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&QuestInfoRec::m_ID),
            Formats::Localised(&QuestInfoRec::m_InfoName_lang));
    }
};
