#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TaxiPathRec {
    public:
    int32_t m_ID;
    int32_t m_FromTaxiNode;
    int32_t m_ToTaxiNode;
    int32_t m_Cost;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TaxiPath.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TaxiPathRec::m_ID),
            &TaxiPathRec::m_FromTaxiNode,
            &TaxiPathRec::m_ToTaxiNode,
            &TaxiPathRec::m_Cost);
    }
};
