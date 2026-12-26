#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Preset spells of a SpellShapeshiftForm.dbc record.
constexpr int32_t NUM_SHAPESHIFT_PRESET_SPELLS = 8;

// Creature displays of a SpellShapeshiftForm.dbc record.
constexpr int32_t NUM_SHAPESHIFT_DISPLAY_IDS = 4;

// Descriptive 3.3.5 client meanings. UNKNOWN does not mean unused in data.
enum SPELL_SHAPESHIFT_FORM_FLAGS : int32_t {
    SPELL_SHAPESHIFT_FORM_FLAG_STANCE = 0x1,
    SPELL_SHAPESHIFT_FORM_FLAG_NOT_TOGGLEABLE = 0x2,
    SPELL_SHAPESHIFT_FORM_FLAG_UNKNOWN_2 = 0x4, // Later reference: PersistOnDeath; unverified in this client.
    SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT = 0x8, // Later CanInteractNPC; native also gates game objects.
    SPELL_SHAPESHIFT_FORM_FLAG_UNKNOWN_4 = 0x10, // Later reference: DontUseWeapon; unverified in this client.
    SPELL_SHAPESHIFT_FORM_FLAG_AGILITY_TO_ATTACK_POWER = 0x20,
    SPELL_SHAPESHIFT_FORM_FLAG_CAN_USE_EQUIPPED_ITEMS = 0x40,
    SPELL_SHAPESHIFT_FORM_FLAG_CAN_USE_ITEMS = 0x80,
    // Also prevents looting while shifted (Players::CanLoot).
    SPELL_SHAPESHIFT_FORM_FLAG_NO_AUTO_UNSHIFT = 0x100,
    SPELL_SHAPESHIFT_FORM_FLAG_UNKNOWN_9 = 0x200, // Later reference: ConsideredDead; unverified in this client.
    SPELL_SHAPESHIFT_FORM_FLAG_RESTRICT_SPELLS_TO_FORM = 0x400,
    SPELL_SHAPESHIFT_FORM_FLAG_CANCEL_STANCE_AT_FLIGHT_MASTER = 0x800,
    SPELL_SHAPESHIFT_FORM_FLAG_SUPPRESS_TEXT_EMOTE_SOUND = 0x1000,
};

class SpellShapeshiftFormRec {
    public:
    int32_t m_ID;
    int32_t m_bonusActionBar;
    const char* m_name_lang;
    int32_t m_flags; // SPELL_SHAPESHIFT_FORM_FLAGS
    int32_t m_creatureType;
    int32_t m_attackIconID;
    int32_t m_combatRoundTime;
    int32_t m_creatureDisplayID [NUM_SHAPESHIFT_DISPLAY_IDS];
    int32_t m_presetSpellID [NUM_SHAPESHIFT_PRESET_SPELLS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellShapeshiftForm.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellShapeshiftFormRec::m_ID),
            &SpellShapeshiftFormRec::m_bonusActionBar,
            Formats::Localised(&SpellShapeshiftFormRec::m_name_lang),
            &SpellShapeshiftFormRec::m_flags,
            &SpellShapeshiftFormRec::m_creatureType,
            &SpellShapeshiftFormRec::m_attackIconID,
            &SpellShapeshiftFormRec::m_combatRoundTime,
            &SpellShapeshiftFormRec::m_creatureDisplayID,
            &SpellShapeshiftFormRec::m_presetSpellID);
    }
};
