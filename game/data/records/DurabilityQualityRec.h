#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class DurabilityQualityRec {
    public:
    int32_t m_id;
    float m_data;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DurabilityQuality.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DurabilityQualityRec::m_id),
            &DurabilityQualityRec::m_data);
    }
};
