#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class AttackAnimTypesRec {
    public:
    int32_t m_id;
    const char* m_AnimName;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AttackAnimTypes.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AttackAnimTypesRec::m_id),
            &AttackAnimTypesRec::m_AnimName);
    }
};
