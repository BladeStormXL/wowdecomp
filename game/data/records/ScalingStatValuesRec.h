#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ScalingStatValuesRec {
    public:
    int32_t m_id;
    int32_t m_charlevel;
    int32_t m_shoulderBudget;
    int32_t m_trinketBudget;
    int32_t m_weaponBudget1h;
    int32_t m_rangedBudget;
    int32_t m_clothShoulderArmor;
    int32_t m_leatherShoulderArmor;
    int32_t m_mailShoulderArmor;
    int32_t m_plateShoulderArmor;
    int32_t m_weaponDps1h;
    int32_t m_weaponDps2h;
    int32_t m_spellcasterDps1h;
    int32_t m_spellcasterDps2h;
    int32_t m_rangedDps;
    int32_t m_wandDps;
    int32_t m_spellPower;
    int32_t m_primaryBudget;
    int32_t m_tertiaryBudget;
    int32_t m_clothCloakArmor;
    int32_t m_clothChestArmor;
    int32_t m_leatherChestArmor;
    int32_t m_mailChestArmor;
    int32_t m_plateChestArmor;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ScalingStatValues.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ScalingStatValuesRec::m_id),
            &ScalingStatValuesRec::m_charlevel,
            &ScalingStatValuesRec::m_shoulderBudget,
            &ScalingStatValuesRec::m_trinketBudget,
            &ScalingStatValuesRec::m_weaponBudget1h,
            &ScalingStatValuesRec::m_rangedBudget,
            &ScalingStatValuesRec::m_clothShoulderArmor,
            &ScalingStatValuesRec::m_leatherShoulderArmor,
            &ScalingStatValuesRec::m_mailShoulderArmor,
            &ScalingStatValuesRec::m_plateShoulderArmor,
            &ScalingStatValuesRec::m_weaponDps1h,
            &ScalingStatValuesRec::m_weaponDps2h,
            &ScalingStatValuesRec::m_spellcasterDps1h,
            &ScalingStatValuesRec::m_spellcasterDps2h,
            &ScalingStatValuesRec::m_rangedDps,
            &ScalingStatValuesRec::m_wandDps,
            &ScalingStatValuesRec::m_spellPower,
            &ScalingStatValuesRec::m_primaryBudget,
            &ScalingStatValuesRec::m_tertiaryBudget,
            &ScalingStatValuesRec::m_clothCloakArmor,
            &ScalingStatValuesRec::m_clothChestArmor,
            &ScalingStatValuesRec::m_leatherChestArmor,
            &ScalingStatValuesRec::m_mailChestArmor,
            &ScalingStatValuesRec::m_plateChestArmor);
    }
};
