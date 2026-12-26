#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class WorldSafeLocsRec {
    public:
    int32_t m_ID;
    int32_t m_continent;
    float m_loc [3];
    const char* m_AreaName_lang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldSafeLocs.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WorldSafeLocsRec::m_ID),
            &WorldSafeLocsRec::m_continent,
            &WorldSafeLocsRec::m_loc,
            Formats::Localised(&WorldSafeLocsRec::m_AreaName_lang));
    }
};
