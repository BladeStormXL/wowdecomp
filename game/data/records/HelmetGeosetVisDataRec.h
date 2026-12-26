#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Hidden geoset groups of a HelmetGeosetVisData.dbc record.
constexpr int32_t NUM_HELMET_HIDE_GEOSETS = 7;

class HelmetGeosetVisDataRec {
    public:
    int32_t m_ID;
    int32_t m_hideGeoset [NUM_HELMET_HIDE_GEOSETS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\HelmetGeosetVisData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&HelmetGeosetVisDataRec::m_ID),
            &HelmetGeosetVisDataRec::m_hideGeoset);
    }
};
