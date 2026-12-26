#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class AreaTriggerRec {
    public:
    int32_t m_ID;
    int32_t m_ContinentID;
    float m_pos [3];
    float m_radius;
    float m_boxLength;
    float m_boxWidth;
    float m_boxHeight;
    float m_boxYaw;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AreaTrigger.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AreaTriggerRec::m_ID),
            &AreaTriggerRec::m_ContinentID,
            &AreaTriggerRec::m_pos,
            &AreaTriggerRec::m_radius,
            &AreaTriggerRec::m_boxLength,
            &AreaTriggerRec::m_boxWidth,
            &AreaTriggerRec::m_boxHeight,
            &AreaTriggerRec::m_boxYaw);
    }
};
