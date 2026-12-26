#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class HolidayNamesRec {
    public:
    int32_t m_id;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\HolidayNames.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&HolidayNamesRec::m_id),
            Formats::Localised(&HolidayNamesRec::m_name));
    }
};
