#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class DurabilityCostsRec {
    public:
    enum SUBCLASS_COST_COUNTS : int32_t {
        NUM_WEAPON_SUBCLASS_COSTS = 21,
        NUM_ARMOR_SUBCLASS_COSTS = 8,
    };

    int32_t m_id;
    int32_t m_weaponSubClassCost [DurabilityCostsRec::NUM_WEAPON_SUBCLASS_COSTS];
    int32_t m_armorSubClassCost [DurabilityCostsRec::NUM_ARMOR_SUBCLASS_COSTS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DurabilityCosts.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DurabilityCostsRec::m_id),
            &DurabilityCostsRec::m_weaponSubClassCost,
            &DurabilityCostsRec::m_armorSubClassCost);
    }
};
