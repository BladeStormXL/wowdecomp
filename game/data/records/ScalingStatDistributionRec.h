#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Length of ScalingStatDistributionRec::m_statID and m_bonus.
constexpr int32_t NUM_SCALING_STAT_DISTRIBUTION_STATS = 10;

class ScalingStatDistributionRec {
    public:
    int32_t m_id;
    int32_t m_statID [NUM_SCALING_STAT_DISTRIBUTION_STATS];
    int32_t m_bonus [NUM_SCALING_STAT_DISTRIBUTION_STATS];
    int32_t m_maxlevel;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ScalingStatDistribution.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ScalingStatDistributionRec::m_id),
            &ScalingStatDistributionRec::m_statID,
            &ScalingStatDistributionRec::m_bonus,
            &ScalingStatDistributionRec::m_maxlevel);
    }
};
