#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class PowerDisplayRec {
    public:
    int32_t m_id;
    int32_t m_actualType;
    const char* m_globalStringBaseTag;
    int8_t m_red;
    int8_t m_green;
    int8_t m_blue;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\PowerDisplay.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&PowerDisplayRec::m_id),
            &PowerDisplayRec::m_actualType,
            &PowerDisplayRec::m_globalStringBaseTag,
            &PowerDisplayRec::m_red,
            &PowerDisplayRec::m_green,
            &PowerDisplayRec::m_blue);
    }
};
