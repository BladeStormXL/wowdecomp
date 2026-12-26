#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class AuctionHouseRec {
    public:
    int32_t m_id;
    int32_t m_factionID;
    int32_t m_depositRate;
    int32_t m_consignmentRate;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AuctionHouse.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AuctionHouseRec::m_id),
            &AuctionHouseRec::m_factionID,
            &AuctionHouseRec::m_depositRate,
            &AuctionHouseRec::m_consignmentRate,
            Formats::Localised(&AuctionHouseRec::m_name));
    }
};
