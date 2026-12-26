#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtBarberShopCostBaseRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtBarberShopCostBase.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtBarberShopCostBaseRec::m_generatedID),
            &gtBarberShopCostBaseRec::m_data);
    }
};
