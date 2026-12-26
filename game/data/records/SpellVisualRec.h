#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include <windows.h>

// Descriptive names from the 3.3.5 client tests of SpellVisualRec::m_flags.
// UNKNOWN records an unresolved meaning; it does not imply an unused data bit.
enum SPELL_VISUAL_FLAGS : int32_t {
    SPELL_VISUAL_FLAG_ONE_MISSILE_OR_BEAM_PER_TARGET = 0x1,
    SPELL_VISUAL_FLAG_UNKNOWN_1 = 0x2,
    SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY = 0x4,
    SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS = 0x8,
    SPELL_VISUAL_FLAG_SOUNDS_DO_NOT_ATTACH_TO_TARGET = 0x10,
    SPELL_VISUAL_FLAG_DISPLAY_MISSILE_DURING_PRECAST = 0x20,
    SPELL_VISUAL_FLAG_NO_WOUND_ANIMATION_ON_IMPACT = 0x40,
    SPELL_VISUAL_FLAG_USE_CLIENT_ANIMATED_TIME_FOR_MISSILE = 0x80,
    SPELL_VISUAL_FLAG_NO_MISSILE_IF_NO_TARGETS = 0x100,
    SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS = 0x200,
};

// Negative SpellVisual missile-model IDs select item models instead of effect records.
enum SPELL_MISSILE_MODEL_SOURCE : int32_t {
    SPELL_MISSILE_MODEL_MAINHAND = -1,
    SPELL_MISSILE_MODEL_OFFHAND = -2,
    SPELL_MISSILE_MODEL_RANGED = -3,
    SPELL_MISSILE_MODEL_AMMUNITION = -4,
    // Shares the native ammunition-model call; the distinction between -4/-5 is unresolved.
    SPELL_MISSILE_MODEL_AMMUNITION_5 = -5,
};

// Native unsigned comparison selects exactly -2 and -1, not all signed IDs >= -2.
constexpr uint32_t SPELL_MISSILE_MODEL_HAND_WEAPON_UNSIGNED_MIN = static_cast<uint32_t>(SPELL_MISSILE_MODEL_OFFHAND);

// Fixed-point scale of the three missile follow-ground DBC parameters.
constexpr float SPELL_VISUAL_GROUND_PARAMETER_SCALE = 0.001f;

// Copied unchanged into CMissile::m_motionFlags by all four launch paths.
// Bits 1, 4 and 8 are the observed tests; other raw bits remain preserved.
enum SPELL_VISUAL_FOLLOW_GROUND_FLAGS : int32_t {
    SPELL_VISUAL_FOLLOW_GROUND_ENABLED = 0x1,
    // Blend toward the extrapolated forward point rather than the stored impact point.
    SPELL_VISUAL_FOLLOW_GROUND_APPROACH_FORWARD_POINT = 4,
    // With ENABLED, use the target base height and resolve an explicit impact-kit position.
    SPELL_VISUAL_FOLLOW_GROUND_TARGET_BASE_HEIGHT = 8,
};

class SpellVisualRec {
    public:
    int32_t m_ID;
    int32_t m_precastKit;
    int32_t m_castKit;
    int32_t m_impactKit;
    int32_t m_stateKit;
    int32_t m_stateDoneKit;
    int32_t m_channelKit;
    BOOL m_hasMissile;
    int32_t m_missileModel;
    int32_t m_missilePathType;
    int32_t m_missileDestinationAttachment;
    int32_t m_missileSound;
    int32_t m_animEventSoundID;
    int32_t m_flags; // SPELL_VISUAL_FLAGS
    int32_t m_casterImpactKit;
    int32_t m_targetImpactKit;
    int32_t m_missileAttachment;
    int32_t m_missileFollowGroundHeight;
    int32_t m_missileFollowGroundDropSpeed;
    int32_t m_missileFollowGroundApproach;
    int32_t m_missileFollowGroundFlags;
    int32_t m_missileMotion;
    int32_t m_missileTargetingKit;
    int32_t m_instantAreaKit;
    int32_t m_impactAreaKit;
    int32_t m_persistentAreaKit;
    float m_missileCastOffset [3];
    float m_missileImpactOffset [3];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellVisual.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellVisualRec::m_ID),
            &SpellVisualRec::m_precastKit,
            &SpellVisualRec::m_castKit,
            &SpellVisualRec::m_impactKit,
            &SpellVisualRec::m_stateKit,
            &SpellVisualRec::m_stateDoneKit,
            &SpellVisualRec::m_channelKit,
            &SpellVisualRec::m_hasMissile,
            &SpellVisualRec::m_missileModel,
            &SpellVisualRec::m_missilePathType,
            &SpellVisualRec::m_missileDestinationAttachment,
            &SpellVisualRec::m_missileSound,
            &SpellVisualRec::m_animEventSoundID,
            &SpellVisualRec::m_flags,
            &SpellVisualRec::m_casterImpactKit,
            &SpellVisualRec::m_targetImpactKit,
            &SpellVisualRec::m_missileAttachment,
            &SpellVisualRec::m_missileFollowGroundHeight,
            &SpellVisualRec::m_missileFollowGroundDropSpeed,
            &SpellVisualRec::m_missileFollowGroundApproach,
            &SpellVisualRec::m_missileFollowGroundFlags,
            &SpellVisualRec::m_missileMotion,
            &SpellVisualRec::m_missileTargetingKit,
            &SpellVisualRec::m_instantAreaKit,
            &SpellVisualRec::m_impactAreaKit,
            &SpellVisualRec::m_persistentAreaKit,
            &SpellVisualRec::m_missileCastOffset,
            &SpellVisualRec::m_missileImpactOffset);
    }
};
