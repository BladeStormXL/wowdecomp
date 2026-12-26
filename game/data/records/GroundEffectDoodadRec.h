#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GroundEffectDoodadRec {
    public:
    int32_t m_ID;
    const char* m_doodadpath;
    int32_t m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GroundEffectDoodad.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GroundEffectDoodadRec::m_ID),
            &GroundEffectDoodadRec::m_doodadpath,
            &GroundEffectDoodadRec::m_flags);
    }
};
