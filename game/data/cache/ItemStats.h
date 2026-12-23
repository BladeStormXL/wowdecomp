#ifndef WOW_SOURCE_OBJECT_ITEMSTATS_H
#define WOW_SOURCE_OBJECT_ITEMSTATS_H

#include <cstddef>
#include <cstdint>
#include "game/entities/items/ItemTypes.h"
#include "game/entities/objects/Types.h"

class CDataStore;

constexpr int32_t NUM_ITEM_FLAG_FIELDS = 2;

// 12213 RTTI: ItemStats_C : ItemStats. ItemStats owns the data and the virtual
// destructor that frees the strings; 0.5.3 has ItemStats::Pack and ItemStats_C::Unpack.
class ItemStats {
    public:
    // Inferred name: length of m_name.
    static const int32_t NUM_NAMES = 4;

    uint32_t m_class;
    uint32_t m_subClass;
    uint32_t m_soundOverrideSubclass;
    uint32_t m_displayId;
    uint32_t m_quality;
    uint32_t m_flags [NUM_ITEM_FLAG_FIELDS];
    int32_t m_buyPrice;
    uint32_t m_sellPrice;
    uint32_t m_inventoryType;
    uint32_t m_allowableClass;
    uint32_t m_allowableRace;
    uint32_t m_itemLevel;
    uint32_t m_requiredLevel;
    uint32_t m_requiredSkill;
    uint32_t m_requiredSkillRank;
    uint32_t m_requiredSpell;
    uint32_t m_requiredHonorRank;
    uint32_t m_requiredCityRank;
    uint32_t m_requiredReputationFaction;
    uint32_t m_requiredReputationRank;
    uint32_t m_maxCount;
    int32_t m_stackable;
    uint32_t m_containerSlots;
    int32_t m_statsCount;
    uint32_t m_statType [NUM_ITEM_STATS];
    uint32_t m_statValue [NUM_ITEM_STATS];
    uint32_t m_scalingStatDistribution;
    uint32_t m_scalingStatValue;
    float m_damageMin [NUM_ITEM_DAMAGES];
    float m_damageMax [NUM_ITEM_DAMAGES];
    uint32_t m_damageType [NUM_ITEM_DAMAGES];
    uint32_t m_resistances [SPELL_SCHOOL::NUM_SPELL_SCHOOLS];
    int32_t m_delay;
    uint32_t m_ammoType;
    float m_rangedModRange;
    uint32_t m_spellId [NUM_ITEM_SPELLS];
    uint32_t m_spellTrigger [NUM_ITEM_SPELLS];
    int32_t m_spellCharges [NUM_ITEM_SPELLS];
    uint32_t m_spellCooldown [NUM_ITEM_SPELLS];
    uint32_t m_spellCategory [NUM_ITEM_SPELLS];
    uint32_t m_spellCategoryCooldown [NUM_ITEM_SPELLS];
    uint32_t m_bonding;
    char* m_description;
    uint32_t m_pageText;
    uint32_t m_languageId;
    uint32_t m_pageMaterial;
    uint32_t m_startQuest;
    uint32_t m_lockId;
    uint32_t m_material;
    uint32_t m_sheatheType;
    uint32_t m_randomProperty;
    uint32_t m_randomSuffix;
    uint32_t m_block;
    uint32_t m_itemSet;
    uint32_t m_maxDurability;
    uint32_t m_area;
    uint32_t m_map;
    uint32_t m_bagFamily;
    uint32_t m_totemCategory;
    uint32_t m_socketColor [MAX_NUM_SOCKETS]; // SOCKET_COLOR mask
    uint32_t m_socketContent [MAX_NUM_SOCKETS];
    uint32_t m_socketBonus;
    uint32_t m_gemProperties;
    uint32_t m_requiredDisenchantSkill;
    float m_armorDamageModifier;
    uint32_t m_duration;
    uint32_t m_itemLimitCategory;
    uint32_t m_holidayId;
    char* m_name [NUM_NAMES];

    virtual ~ItemStats();

    ItemStats();
    void Pack(CDataStore* msg);

    // Raw item scaling word: independent budget, armor and damage selectors,
    // plus spell power. Multiple bits within a selector retain the default path.
    enum SCALING_STAT_FLAGS : uint32_t {
        BUDGET_SHOULDER = 0x1,
        BUDGET_TRINKET = 0x2,
        BUDGET_WEAPON_ONE_HAND = 0x4,
        BUDGET_PRIMARY = 0x8,
        BUDGET_RANGED = 0x10,
        ARMOR_CLOTH_SHOULDER = 0x20,
        ARMOR_LEATHER_SHOULDER = 0x40,
        ARMOR_MAIL_SHOULDER = 0x80,
        ARMOR_PLATE_SHOULDER = 0x100,
        DAMAGE_ONE_HAND = 0x200,
        DAMAGE_TWO_HAND = 0x400,
        DAMAGE_CASTER_ONE_HAND = 0x800,
        DAMAGE_CASTER_TWO_HAND = 0x1000,
        DAMAGE_RANGED = 0x2000,
        DAMAGE_WAND = 0x4000,
        SPELL_POWER = 0x8000,
        BUDGET_TERTIARY = 0x40000,
        ARMOR_CLOTH_CLOAK = 0x80000,
        ARMOR_CLOTH_CHEST = 0x100000,
        ARMOR_LEATHER_CHEST = 0x200000,
        ARMOR_MAIL_CHEST = 0x400000,
        ARMOR_PLATE_CHEST = 0x800000,
        BUDGET_MASK = 0x4001F,
        ARMOR_MASK = 0xF801E0,
        DAMAGE_MASK = 0x7E00,
    };
};

class ItemStats_C : public ItemStats {
    public:
    static const uint32_t s_cacheVersion = 5;

    void Unpack(CDataStore* msg);
    const char* GetName(int32_t index) const;
};

#endif
