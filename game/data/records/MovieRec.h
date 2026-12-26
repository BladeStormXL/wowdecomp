#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class MovieRec {
    public:
    int32_t m_id;
    const char* m_filename;
    int32_t m_volume;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Movie.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&MovieRec::m_id),
            &MovieRec::m_filename,
            &MovieRec::m_volume);
    }
};
