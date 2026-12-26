#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class VehicleUIIndicatorRec {
    public:
    int32_t m_id;
    const char* m_backgroundTexture;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\VehicleUIIndicator.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&VehicleUIIndicatorRec::m_id),
            &VehicleUIIndicatorRec::m_backgroundTexture);
    }
};
