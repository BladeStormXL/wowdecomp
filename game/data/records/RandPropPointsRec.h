#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Points per quality of a RandPropPoints.dbc record.
constexpr int32_t NUM_RAND_PROP_POINTS = 5;

class RandPropPointsRec {
    public:
    int32_t m_id;
    int32_t m_epic [NUM_RAND_PROP_POINTS];
    int32_t m_superior [NUM_RAND_PROP_POINTS];
    int32_t m_good [NUM_RAND_PROP_POINTS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\RandPropPoints.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&RandPropPointsRec::m_id),
            &RandPropPointsRec::m_epic,
            &RandPropPointsRec::m_superior,
            &RandPropPointsRec::m_good);
    }
};
