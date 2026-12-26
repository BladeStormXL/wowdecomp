#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TaxiNodesRec {
    public:
    int32_t m_ID;
    int32_t m_ContinentID;
    float m_pos [3];
    const char* m_Name_lang;
    int32_t m_mountCreatureID [2];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TaxiNodes.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TaxiNodesRec::m_ID),
            &TaxiNodesRec::m_ContinentID,
            &TaxiNodesRec::m_pos,
            Formats::Localised(&TaxiNodesRec::m_Name_lang),
            &TaxiNodesRec::m_mountCreatureID);
    }
};
