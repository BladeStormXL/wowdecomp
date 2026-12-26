#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Set bonus spells of an ItemSet.dbc record.
constexpr int32_t NUM_ITEM_SET_SPELLS = 8;

// Items of an ItemSet.dbc record.
constexpr int32_t NUM_ITEM_SET_ITEMS = 17;

class ItemSetRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_itemID [NUM_ITEM_SET_ITEMS];
    int32_t m_setSpellID [NUM_ITEM_SET_SPELLS];
    int32_t m_setThreshold [NUM_ITEM_SET_SPELLS];
    int32_t m_requiredSkill;
    int32_t m_requiredSkillRank;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemSet.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemSetRec::m_id),
            Formats::Localised(&ItemSetRec::m_name),
            &ItemSetRec::m_itemID,
            &ItemSetRec::m_setSpellID,
            &ItemSetRec::m_setThreshold,
            &ItemSetRec::m_requiredSkill,
            &ItemSetRec::m_requiredSkillRank);
    }
};
