#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ParticleColorRec {
    public:
    int32_t m_id;
    int32_t m_start [3];
    int32_t m_mid [3];
    int32_t m_end [3];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ParticleColor.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ParticleColorRec::m_id),
            &ParticleColorRec::m_start,
            &ParticleColorRec::m_mid,
            &ParticleColorRec::m_end);
    }
};
