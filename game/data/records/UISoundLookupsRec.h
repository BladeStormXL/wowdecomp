#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class UISoundLookupsRec {
    public:
    int32_t m_ID;
    int32_t m_SoundID;
    const char* m_SoundName;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\UISoundLookups.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&UISoundLookupsRec::m_ID),
            &UISoundLookupsRec::m_SoundID,
            &UISoundLookupsRec::m_SoundName);
    }
};
