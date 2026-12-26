#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LoadingScreenTaxiSplinesRec {
    public:
    int32_t m_id;
    int32_t m_pathID;
    float m_locx [8];
    float m_locy [8];
    int32_t m_legIndex;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LoadingScreenTaxiSplines.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LoadingScreenTaxiSplinesRec::m_id),
            &LoadingScreenTaxiSplinesRec::m_pathID,
            &LoadingScreenTaxiSplinesRec::m_locx,
            &LoadingScreenTaxiSplinesRec::m_locy,
            &LoadingScreenTaxiSplinesRec::m_legIndex);
    }
};
