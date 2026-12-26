#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class HolidayDescriptionsRec {
    public:
    int32_t m_id;
    const char* m_description;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\HolidayDescriptions.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&HolidayDescriptionsRec::m_id),
            Formats::Localised(&HolidayDescriptionsRec::m_description));
    }
};
