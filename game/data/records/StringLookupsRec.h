#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class StringLookupsRec {
    public:
    int32_t m_ID;
    const char* m_String;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\StringLookups.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&StringLookupsRec::m_ID),
            &StringLookupsRec::m_String);
    }
};
