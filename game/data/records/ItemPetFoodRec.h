#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ItemPetFoodRec {
    public:
    int32_t m_id;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemPetFood.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemPetFoodRec::m_id),
            Formats::Localised(&ItemPetFoodRec::m_name));
    }
};
