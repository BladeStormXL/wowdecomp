#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Ground blood textures of a UnitBlood.dbc record.
constexpr int32_t NUM_UNIT_BLOOD_GROUND_BLOOD = 5;

class UnitBloodRec {
    public:
    int32_t m_ID;
    int32_t m_CombatBloodSpurtFront [2];
    int32_t m_CombatBloodSpurtBack [2];
    const char* m_GroundBlood [NUM_UNIT_BLOOD_GROUND_BLOOD];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\UnitBlood.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&UnitBloodRec::m_ID),
            &UnitBloodRec::m_CombatBloodSpurtFront,
            &UnitBloodRec::m_CombatBloodSpurtBack,
            &UnitBloodRec::m_GroundBlood);
    }
};
