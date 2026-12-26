#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CharTitlesRec {
    public:
    int32_t m_id;
    int32_t m_conditionID;
    const char* m_name; // max 255 bytes: strcpy into 256-byte buffers
    const char* m_name1; // max 255 bytes: strcpy into 256-byte buffers
    int32_t m_maskID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CharTitles.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CharTitlesRec::m_id),
            &CharTitlesRec::m_conditionID,
            Formats::Localised(&CharTitlesRec::m_name),
            Formats::Localised(&CharTitlesRec::m_name1),
            &CharTitlesRec::m_maskID);
    }
};
