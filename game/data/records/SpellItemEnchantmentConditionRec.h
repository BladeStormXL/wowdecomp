#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Conditions of a SpellItemEnchantmentCondition.dbc record.
constexpr int32_t NUM_ENCHANTMENT_CONDITIONS = 5;

class SpellItemEnchantmentConditionRec {
    public:
    int32_t m_id;
    int8_t m_ltOperandType [NUM_ENCHANTMENT_CONDITIONS];
    int32_t m_ltOperand [NUM_ENCHANTMENT_CONDITIONS];
    int8_t m_operator [NUM_ENCHANTMENT_CONDITIONS];
    int8_t m_rtOperandType [NUM_ENCHANTMENT_CONDITIONS];
    int32_t m_rtOperand [NUM_ENCHANTMENT_CONDITIONS];
    int8_t m_logic [NUM_ENCHANTMENT_CONDITIONS];

    // The packed file stores five signed bytes; these constants name their
    // comparison meaning without widening the raw m_operator array.
    enum COMPARISON_OPERATOR : int32_t {
        OPERATOR_EQUAL = 0,
        OPERATOR_NOT_EQUAL = 1,
        OPERATOR_LESS_THAN = 2,
        OPERATOR_GREATER_THAN = 3,
        OPERATOR_LESS_OR_EQUAL = 4,
        OPERATOR_GREATER_OR_EQUAL = 5,
    };

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellItemEnchantmentCondition.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellItemEnchantmentConditionRec::m_id),
            &SpellItemEnchantmentConditionRec::m_ltOperandType,
            &SpellItemEnchantmentConditionRec::m_ltOperand,
            &SpellItemEnchantmentConditionRec::m_operator,
            &SpellItemEnchantmentConditionRec::m_rtOperandType,
            &SpellItemEnchantmentConditionRec::m_rtOperand,
            &SpellItemEnchantmentConditionRec::m_logic);
    }
};
