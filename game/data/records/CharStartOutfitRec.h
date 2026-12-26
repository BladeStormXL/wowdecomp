#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Items of a CharStartOutfit.dbc record.
constexpr int32_t NUM_CHAR_START_OUTFIT_ITEMS = 24;

class CharStartOutfitRec {
    public:
    int32_t m_ID;
    int8_t m_raceID;
    int8_t m_classID;
    int8_t m_sexID;
    int8_t m_outfitID;
    int32_t m_ItemID [NUM_CHAR_START_OUTFIT_ITEMS];
    int32_t m_DisplayItemID [NUM_CHAR_START_OUTFIT_ITEMS];
    int32_t m_InventoryType [NUM_CHAR_START_OUTFIT_ITEMS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CharStartOutfit.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CharStartOutfitRec::m_ID),
            &CharStartOutfitRec::m_raceID,
            &CharStartOutfitRec::m_classID,
            &CharStartOutfitRec::m_sexID,
            &CharStartOutfitRec::m_outfitID,
            &CharStartOutfitRec::m_ItemID,
            &CharStartOutfitRec::m_DisplayItemID,
            &CharStartOutfitRec::m_InventoryType);
    }
};
