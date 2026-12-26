#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class gtNPCManaCostScalerRec {
    public:
    float m_data;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\gtNPCManaCostScaler.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&gtNPCManaCostScalerRec::m_generatedID),
            &gtNPCManaCostScalerRec::m_data);
    }
};
