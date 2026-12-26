#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class AnimationDataRec {
    public:
    // Separate flag words from AnimationData.dbc; only observed bit meanings are named.

      // commented flags are used in animationdata.dbc but unsued by the client.(possibly server related)
    enum WeaponFlags : int32_t {
        // ANIM_WEAPON_FLAG_UNUSED_0 = 0x1,
        // ANIM_WEAPON_FLAG_UNUSED_1 = 0x2,
        ANIM_WEAPON_FLAG_UNKNOWN_2 = 0x4, // sheathe related
        // ANIM_WEAPON_FLAG_UNUSED_3 = 0x8,
        ANIM_WEAPON_FLAG_SHEATHE = 0x10, // MoveWeaponsToSheath.
        ANIM_WEAPON_FLAG_UNSHEATHE = 0x20, // MoveMeleeWeaponsToHand 
    };

    enum BodyFlags : int32_t {
        // ANIM_BODY_FLAG_UNKNOWN_0 = 0x1,
        // ANIM_BODY_FLAG_UNKNOWN_1 = 0x2,
        // ANIM_BODY_FLAG_UNKNOWN_2 = 0x4,
        // ANIM_BODY_FLAG_UNKNOWN_3 = 0x8,
        // ANIM_BODY_FLAG_UNUSED_4 = 0x10,
        // ANIM_BODY_FLAG_UNKNOWN_5 = 0x20,
        // ANIM_BODY_FLAG_UNKNOWN_6 = 0x40,
        ANIM_BODY_FLAG_SUPPRESS_MOVEMENT = 0x80,
        // ANIM_BODY_FLAG_UNKNOWN_8 = 0x100, // Most emotes use this flag.
        // ANIM_BODY_FLAG_UNKNOWN_9 = 0x200,
        // ANIM_BODY_FLAG_UNKNOWN_10 = 0x400,
        // ANIM_BODY_FLAG_UNKNOWN_11 = 0x800,
    };

    enum FallbackFlags : int32_t {
        // ANIM_FLAG_UNKNOWN_0 = 0x1,
        // ANIM_FLAG_UNKNOWN_1 = 0x2,
        // ANIM_FLAG_UNKNOWN_2 = 0x4,
        // ANIM_FLAG_UNKNOWN_3 = 0x8,
        ANIM_FLAG_REVERSE_FALLBACK = 0x10, // FallbackPlaysBackwards
        ANIM_FLAG_FREEZE_FALLBACK = 0x20, // FallbackHoldsLastFrame
        // ANIM_FLAG_UNKNOWN_6 = 0x40, // all emotes use this flag.
    };

    int32_t m_id; // Global ANIMATION_ID.
    const char* m_name;
    int32_t m_weaponflags;
    int32_t m_bodyflags;
    int32_t m_flags; // FallbackFlags
    int32_t m_fallback; // Global ANIMATION_ID.
    int32_t m_behaviorID; // Base ANIMATION_ID shared by behavior tiers.
    int32_t m_behaviorTier;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AnimationData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AnimationDataRec::m_id),
            &AnimationDataRec::m_name,
            &AnimationDataRec::m_weaponflags,
            &AnimationDataRec::m_bodyflags,
            &AnimationDataRec::m_flags,
            &AnimationDataRec::m_fallback,
            &AnimationDataRec::m_behaviorID,
            &AnimationDataRec::m_behaviorTier);
    }
};
