#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellDispelTypeRec {
    public:
    int32_t m_ID;
    const char* m_name_lang;
    int32_t m_mask;
    int32_t m_immunityPossible;
    const char* m_internalName;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellDispelType.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellDispelTypeRec::m_ID),
            Formats::Localised(&SpellDispelTypeRec::m_name_lang),
            &SpellDispelTypeRec::m_mask,
            &SpellDispelTypeRec::m_immunityPossible,
            &SpellDispelTypeRec::m_internalName);
    }
};
