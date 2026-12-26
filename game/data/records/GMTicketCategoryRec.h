#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GMTicketCategoryRec {
    public:
    int32_t m_id;
    const char* m_category;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GMTicketCategory.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GMTicketCategoryRec::m_id),
            Formats::Localised(&GMTicketCategoryRec::m_category));
    }
};
