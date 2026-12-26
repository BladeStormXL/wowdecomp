#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SoundFilterRec {
    public:
    int32_t m_id;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundFilter.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundFilterRec::m_id),
            &SoundFilterRec::m_name);
    }
};
