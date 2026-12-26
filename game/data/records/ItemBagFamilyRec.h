#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ItemBagFamilyRec {
    public:
    int32_t m_id;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemBagFamily.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemBagFamilyRec::m_id),
            Formats::Localised(&ItemBagFamilyRec::m_name));
    }
};
