#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ObjectEffectPackageRec {
    public:
    int32_t m_id;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ObjectEffectPackage.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ObjectEffectPackageRec::m_id),
            &ObjectEffectPackageRec::m_name);
    }
};
