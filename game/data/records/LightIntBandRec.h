#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LightIntBandRec {
    public:
    int32_t m_id;
    int32_t m_num;
    int32_t m_time [16];
    int32_t m_data [16];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LightIntBand.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LightIntBandRec::m_id),
            &LightIntBandRec::m_num,
            &LightIntBandRec::m_time,
            &LightIntBandRec::m_data);
    }
};
