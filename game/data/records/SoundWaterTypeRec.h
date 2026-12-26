#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SoundWaterTypeRec {
    public:
    int32_t m_ID;
    int32_t m_soundType;
    int32_t m_soundSubtype;
    int32_t m_SoundID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundWaterType.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundWaterTypeRec::m_ID),
            &SoundWaterTypeRec::m_soundType,
            &SoundWaterTypeRec::m_soundSubtype,
            &SoundWaterTypeRec::m_SoundID);
    }
};
