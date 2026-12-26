#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellDescriptionVariablesRec {
    public:
    int32_t m_id;
    const char* m_variables;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellDescriptionVariables.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellDescriptionVariablesRec::m_id),
            &SpellDescriptionVariablesRec::m_variables);
    }
};
