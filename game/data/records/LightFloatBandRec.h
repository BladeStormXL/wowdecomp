#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LightFloatBandRec {
    public:
    int32_t m_id;
    int32_t m_num;
    int32_t m_time [16];
    float m_data [16];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LightFloatBand.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LightFloatBandRec::m_id),
            &LightFloatBandRec::m_num,
            &LightFloatBandRec::m_time,
            &LightFloatBandRec::m_data);
    }
};
