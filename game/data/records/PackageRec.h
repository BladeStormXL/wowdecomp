#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class PackageRec {
    public:
    int32_t m_id;
    const char* m_icon;
    int32_t m_cost;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Package.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&PackageRec::m_id),
            &PackageRec::m_icon,
            &PackageRec::m_cost,
            Formats::Localised(&PackageRec::m_name));
    }
};
