#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Four independent procedural-effect slots in SpellVisualKit.dbc.
constexpr int32_t NUM_SPELL_VISUAL_CHAR_PROCS = 4;

// Length of SpellVisualKitRec::m_specialEffect.
constexpr int32_t NUM_SPELL_VISUAL_SPECIAL_EFFECTS = 3;

// SpellVisualKit.dbc record IDs the client selects directly, named from their
// effect model.
enum SPELL_VISUAL_KIT_ID : int32_t {
    SPELL_VISUAL_KIT_ID_GHOST = 989, // chest effect "Spells\Ghost_state.mdx"
};

// Descriptive client behavior. Unresolved meanings remain UNKNOWN, not UNUSED.
// IDs 0 and 12 share the native chain-lightning branch.
enum SPELL_VISUAL_CHAR_PROC : int32_t {
    SPELL_VISUAL_CHAR_PROC_NONE = -1,
    SPELL_VISUAL_CHAR_PROC_CHAIN_LIGHTNING = 0,
    SPELL_VISUAL_CHAR_PROC_COLOR_TINT = 1,
    SPELL_VISUAL_CHAR_PROC_UNKNOWN_2 = 2, // Reference: Scale; not established by this dispatcher.
    SPELL_VISUAL_CHAR_PROC_UNKNOWN_3 = 3,
    SPELL_VISUAL_CHAR_PROC_UNKNOWN_4 = 4, // Reference: Emissive; not established by this dispatcher.
    SPELL_VISUAL_CHAR_PROC_UNKNOWN_5 = 5,
    SPELL_VISUAL_CHAR_PROC_ECLIPSE = 6,
    SPELL_VISUAL_CHAR_PROC_UNKNOWN_7 = 7, // Reference: Stand/Walk Anim; not established by this dispatcher.
    SPELL_VISUAL_CHAR_PROC_WEAPON_TRAIL = 8,
    SPELL_VISUAL_CHAR_PROC_BLIZZARD = 9,
    SPELL_VISUAL_CHAR_PROC_UNKNOWN_10 = 10, // Reference: Fishing Line; not established by this dispatcher.
    SPELL_VISUAL_CHAR_PROC_FREEZE_ANIMATION = 11,
    SPELL_VISUAL_CHAR_PROC_CHAIN_LIGHTNING_12 = 12,
    SPELL_VISUAL_CHAR_PROC_FLASH_COLOR = 13,
    SPELL_VISUAL_CHAR_PROC_ALPHA = 14,
    SPELL_VISUAL_CHAR_PROC_PROCEDURAL_FADE = 15,
    SPELL_VISUAL_CHAR_PROC_MOUNT_TRANSITION = 16,
    SPELL_VISUAL_CHAR_PROC_ITEM_VISUAL = 17,
};

class SpellVisualKitRec {
    public:
    enum KIT_FLAGS : int32_t {
        NONE = 0x0,
        WAIT_FOR_BEAM_ACTIVATION = 0x1,
        // Reference bit1: PlayImpactKitOncePerMissileVolley; current use unconfirmed.
        FORCE_SPECIFIC_ANIMATION = 0x4,
        BYPASS_ANIMATION_TIERS = 0x8,
        PLAY_SPECIFIC_WEAPON_SPECIAL = 0x10,
        LOOP_STAND_FOR_AURA = 0x20,
        REPEAT_CHANNEL_ANIMATION = 0x40,
        REQUIRES_ACTIVE_SPELL_EFFECT = 0x80,
        DO_NOT_SHEATHE_WEAPON = 0x100,
        IGNORE_PARENT_EFFECTIVE_ALPHA = 0x200, // Reference InheritParentAlpha: effective alpha skips the parent; mesh-alpha inheritance is unchanged.
        SKIP_MOUNT_ALPHA = 0x400,
        RAW_ANIMATION_ID_MASK = 0xC,
    };

    int32_t m_ID;
    int32_t m_startAnimID;
    int32_t m_animID;
    int32_t m_headEffect;
    int32_t m_chestEffect;
    int32_t m_baseEffect;
    int32_t m_leftHandEffect;
    int32_t m_rightHandEffect;
    int32_t m_breathEffect;
    int32_t m_leftWeaponEffect;
    int32_t m_rightWeaponEffect;
    int32_t m_specialEffect [NUM_SPELL_VISUAL_SPECIAL_EFFECTS];
    int32_t m_worldEffect;
    int32_t m_soundID;
    int32_t m_shakeID;
    SPELL_VISUAL_CHAR_PROC m_charProc [NUM_SPELL_VISUAL_CHAR_PROCS];
    float m_charParamZero [NUM_SPELL_VISUAL_CHAR_PROCS];
    float m_charParamOne [NUM_SPELL_VISUAL_CHAR_PROCS];
    float m_charParamTwo [NUM_SPELL_VISUAL_CHAR_PROCS];
    float m_charParamThree [NUM_SPELL_VISUAL_CHAR_PROCS];
    KIT_FLAGS m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellVisualKit.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellVisualKitRec::m_ID),
            &SpellVisualKitRec::m_startAnimID,
            &SpellVisualKitRec::m_animID,
            &SpellVisualKitRec::m_headEffect,
            &SpellVisualKitRec::m_chestEffect,
            &SpellVisualKitRec::m_baseEffect,
            &SpellVisualKitRec::m_leftHandEffect,
            &SpellVisualKitRec::m_rightHandEffect,
            &SpellVisualKitRec::m_breathEffect,
            &SpellVisualKitRec::m_leftWeaponEffect,
            &SpellVisualKitRec::m_rightWeaponEffect,
            &SpellVisualKitRec::m_specialEffect,
            &SpellVisualKitRec::m_worldEffect,
            &SpellVisualKitRec::m_soundID,
            &SpellVisualKitRec::m_shakeID,
            &SpellVisualKitRec::m_charProc,
            &SpellVisualKitRec::m_charParamZero,
            &SpellVisualKitRec::m_charParamOne,
            &SpellVisualKitRec::m_charParamTwo,
            &SpellVisualKitRec::m_charParamThree,
            &SpellVisualKitRec::m_flags);
    }
};
