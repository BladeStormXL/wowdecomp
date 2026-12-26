#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TeamContributionPointsRec {
    public:
    int32_t m_id;
    float m_data;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TeamContributionPoints.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TeamContributionPointsRec::m_id),
            &TeamContributionPointsRec::m_data);
    }
};
