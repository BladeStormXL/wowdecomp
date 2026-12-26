#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum SI2_DSP_TYPE : int32_t;

class SoundFilterElemRec {
    public:
    int32_t m_id;
    int32_t m_soundFilterID;
    int32_t m_orderIndex;
    SI2_DSP_TYPE m_filterType;
    float m_params [9];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundFilterElem.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundFilterElemRec::m_id),
            &SoundFilterElemRec::m_soundFilterID,
            &SoundFilterElemRec::m_orderIndex,
            &SoundFilterElemRec::m_filterType,
            &SoundFilterElemRec::m_params);
    }
};
