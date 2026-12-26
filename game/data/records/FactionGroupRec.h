#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class FactionGroupRec {
    public:
    int32_t m_ID;
    int32_t m_maskID;
    const char* m_internalName;
    const char* m_name_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\FactionGroup.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&FactionGroupRec::m_ID),
            &FactionGroupRec::m_maskID,
            &FactionGroupRec::m_internalName,
            Formats::Localised(&FactionGroupRec::m_name_lang));
    }
};
