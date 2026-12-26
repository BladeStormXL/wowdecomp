#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellRuneCostRec {
    public:
    int32_t m_id;
    int32_t m_blood;
    int32_t m_unholy;
    int32_t m_frost;
    int32_t m_runicPower;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellRuneCost.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellRuneCostRec::m_id),
            &SpellRuneCostRec::m_blood,
            &SpellRuneCostRec::m_unholy,
            &SpellRuneCostRec::m_frost,
            &SpellRuneCostRec::m_runicPower);
    }
};
