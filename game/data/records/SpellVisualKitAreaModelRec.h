#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellVisualKitAreaModelRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_enumID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellVisualKitAreaModel.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellVisualKitAreaModelRec::m_id),
            &SpellVisualKitAreaModelRec::m_name,
            &SpellVisualKitAreaModelRec::m_enumID);
    }
};
