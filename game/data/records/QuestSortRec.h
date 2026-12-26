#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class QuestSortRec {
    public:
    int32_t m_ID;
    const char* m_SortName_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\QuestSort.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&QuestSortRec::m_ID),
            Formats::Localised(&QuestSortRec::m_SortName_lang));
    }
};
