#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GlyphSlotRec {
    public:
    int32_t m_id;
    int32_t m_type;
    int32_t m_tooltip;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GlyphSlot.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GlyphSlotRec::m_id),
            &GlyphSlotRec::m_type,
            &GlyphSlotRec::m_tooltip);
    }
};
