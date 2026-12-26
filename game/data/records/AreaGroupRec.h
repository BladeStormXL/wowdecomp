#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Areas of an AreaGroup.dbc record.
constexpr int32_t NUM_AREA_GROUP_AREAS = 6;

class AreaGroupRec {
    public:
    int32_t m_id;
    int32_t m_areaID [NUM_AREA_GROUP_AREAS];
    int32_t m_nextAreaID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AreaGroup.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AreaGroupRec::m_id),
            &AreaGroupRec::m_areaID,
            &AreaGroupRec::m_nextAreaID);
    }
};
