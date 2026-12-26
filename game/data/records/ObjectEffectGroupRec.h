#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ObjectEffectGroupRec {
    public:
    int32_t m_id;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ObjectEffectGroup.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ObjectEffectGroupRec::m_id),
            &ObjectEffectGroupRec::m_name);
    }
};
