#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellRadiusRec {
    public:
    int32_t m_ID;
    float m_radius;
    float m_radiusPerLevel;
    float m_radiusMax;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellRadius.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellRadiusRec::m_ID),
            &SpellRadiusRec::m_radius,
            &SpellRadiusRec::m_radiusPerLevel,
            &SpellRadiusRec::m_radiusMax);
    }
};
