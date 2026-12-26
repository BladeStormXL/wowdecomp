#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class NamesReservedRec {
    public:
    int32_t m_ID;
    const char* m_Name;
    int32_t m_language;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\NamesReserved.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&NamesReservedRec::m_ID),
            &NamesReservedRec::m_Name,
            &NamesReservedRec::m_language);
    }
};
