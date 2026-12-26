#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/entities/units/Types.h"

class NPCSoundsRec {
    public:
    int32_t m_ID;
    int32_t m_SoundID [NPCSOUNDS::NUM_NPCSOUNDS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\NPCSounds.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&NPCSoundsRec::m_ID),
            &NPCSoundsRec::m_SoundID);
    }
};
