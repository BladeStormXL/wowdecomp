#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class UnitBloodLevelsRec {
    public:
    int32_t m_ID;
    int32_t m_Violencelevel [3];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\UnitBloodLevels.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&UnitBloodLevelsRec::m_ID),
            &UnitBloodLevelsRec::m_Violencelevel);
    }
};
