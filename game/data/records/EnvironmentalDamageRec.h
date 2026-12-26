#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class EnvironmentalDamageRec {
    public:
    int32_t m_id;
    int32_t m_enumID;
    int32_t m_visualkitID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\EnvironmentalDamage.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&EnvironmentalDamageRec::m_id),
            &EnvironmentalDamageRec::m_enumID,
            &EnvironmentalDamageRec::m_visualkitID);
    }
};
