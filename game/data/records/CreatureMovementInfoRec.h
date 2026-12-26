#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CreatureMovementInfoRec {
    public:
    int32_t m_id;
    float m_smoothFacingChaseRate;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureMovementInfo.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureMovementInfoRec::m_id),
            &CreatureMovementInfoRec::m_smoothFacingChaseRate);
    }
};
