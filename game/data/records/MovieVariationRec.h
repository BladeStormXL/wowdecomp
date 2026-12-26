#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class MovieVariationRec {
    public:
    int32_t m_id;
    int32_t m_movieID;
    int32_t m_fileDataID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\MovieVariation.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&MovieVariationRec::m_id),
            &MovieVariationRec::m_movieID,
            &MovieVariationRec::m_fileDataID);
    }
};
