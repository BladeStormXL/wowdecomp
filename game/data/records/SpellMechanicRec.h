#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellMechanicRec {
    public:
    int32_t m_id;
    const char* m_stateName;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellMechanic.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellMechanicRec::m_id),
            Formats::Localised(&SpellMechanicRec::m_stateName));
    }
};
