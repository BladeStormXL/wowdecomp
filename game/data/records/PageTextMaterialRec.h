#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class PageTextMaterialRec {
    public:
    int32_t m_ID;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\PageTextMaterial.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&PageTextMaterialRec::m_ID),
            &PageTextMaterialRec::m_name);
    }
};
