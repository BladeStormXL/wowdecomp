#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Effect slots of a SpellItemEnchantment.dbc record.
constexpr int32_t NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS = 3;

// Effect kinds in the 3.3.5 SpellItemEnchantment.dbc three-slot effect array.
// Names describe behavior; raw file values and unknown-kind fallbacks stay intact.
enum ITEM_ENCHANTMENT_EFFECT : int32_t {
    ENCHANTMENT_EFFECT_NONE                  = 0,
    ENCHANTMENT_EFFECT_COMBAT_SPELL          = 1,
    ENCHANTMENT_EFFECT_WEAPON_DAMAGE         = 2,
    ENCHANTMENT_EFFECT_EQUIP_SPELL           = 3,
    ENCHANTMENT_EFFECT_RESISTANCE            = 4,
    ENCHANTMENT_EFFECT_STAT                  = 5,
    ENCHANTMENT_EFFECT_WEAPON_DPS            = 6,
    ENCHANTMENT_EFFECT_USE_SPELL             = 7,
    ENCHANTMENT_EFFECT_PRISMATIC_SOCKET      = 8,
};

// SpellItemEnchantment.dbc flags tested by the client.
enum ITEM_ENCHANTMENT_FLAGS : int32_t {
    ENCHANTMENT_FLAG_NONE      = 0x00000000,
    // Makes the enchanted item soulbound.
    ENCHANTMENT_FLAG_SOULBOUND = 0x00000001,
    // 3.3.5 Packet_SMSG_ENCHANTMENTLOG skips apply/remove entries when set.
    ENCHANTMENT_FLAG_SUPPRESS_COMBAT_LOG = 0x00000002,
};

class SpellItemEnchantmentRec {
    public:
    int32_t m_ID;
    int32_t m_charges;
    ITEM_ENCHANTMENT_EFFECT m_effect [NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS];
    int32_t m_effectPointsMin [NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS];
    int32_t m_effectPointsMax [NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS];
    int32_t m_effectArg [NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS];
    const char* m_name_lang;
    int32_t m_itemVisual;
    ITEM_ENCHANTMENT_FLAGS m_flags;
    int32_t m_srcItemID;
    int32_t m_conditionID;
    int32_t m_requiredSkillID;
    int32_t m_requiredSkillRank;
    int32_t m_minLevel;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellItemEnchantment.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellItemEnchantmentRec::m_ID),
            &SpellItemEnchantmentRec::m_charges,
            &SpellItemEnchantmentRec::m_effect,
            &SpellItemEnchantmentRec::m_effectPointsMin,
            &SpellItemEnchantmentRec::m_effectPointsMax,
            &SpellItemEnchantmentRec::m_effectArg,
            Formats::Localised(&SpellItemEnchantmentRec::m_name_lang),
            &SpellItemEnchantmentRec::m_itemVisual,
            &SpellItemEnchantmentRec::m_flags,
            &SpellItemEnchantmentRec::m_srcItemID,
            &SpellItemEnchantmentRec::m_conditionID,
            &SpellItemEnchantmentRec::m_requiredSkillID,
            &SpellItemEnchantmentRec::m_requiredSkillRank,
            &SpellItemEnchantmentRec::m_minLevel);
    }
};
