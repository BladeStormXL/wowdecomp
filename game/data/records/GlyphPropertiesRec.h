#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GlyphPropertiesRec {
    public:
    int32_t m_id;
    int32_t m_spellID;
    int32_t m_glyphSlotFlags;
    int32_t m_spellIconID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GlyphProperties.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GlyphPropertiesRec::m_id),
            &GlyphPropertiesRec::m_spellID,
            &GlyphPropertiesRec::m_glyphSlotFlags,
            &GlyphPropertiesRec::m_spellIconID);
    }
};
