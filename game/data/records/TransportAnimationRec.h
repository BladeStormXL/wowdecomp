#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TransportAnimationRec {
    public:
    int32_t m_ID;
    int32_t m_TransportID;
    int32_t m_TimeIndex;
    float m_pos [3];
    int32_t m_sequenceID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TransportAnimation.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TransportAnimationRec::m_ID),
            &TransportAnimationRec::m_TransportID,
            &TransportAnimationRec::m_TimeIndex,
            &TransportAnimationRec::m_pos,
            &TransportAnimationRec::m_sequenceID);
    }
};
