#pragma once

#include <cstdint>
#include <windows.h>
#include "game/data/records/SpellVisualKitRec.h"

int32_t GetAnimBehaviorId(uint32_t animId);
BOOL IsBirthAnim(uint32_t animId);
BOOL IsSubmergedDeathAnim(uint32_t animId);
BOOL IsCorpseAnim(uint32_t animId);
BOOL IsAirborneAnim(uint32_t animId);
BOOL IsDyingAnim(uint32_t animId);
BOOL IsSpecialIdleAnim(uint32_t animId);
BOOL IsDeadOrDyingAnim(uint32_t animId);
BOOL IsEmoteAnim(uint32_t animId);
BOOL IsSpellCastAnim(uint32_t animId);
BOOL IsThrownWeaponAnim(uint32_t animId);
BOOL IsBowAnim(uint32_t animId);
BOOL IsRifleAnim(uint32_t animId);
BOOL IsMeleeAttackAnim(uint32_t animId);
BOOL IsUnarmedAnim(uint32_t animId);
void ApplyKitAnimFlags(SpellVisualKitRec::KIT_FLAGS kitFlags, uint32_t* playbackFlags);
BOOL IsFullBodyAnim(uint32_t animId);
BOOL IsLocomotionAnimId(uint32_t animId);
BOOL IsMeleeOrReadyAnim(uint32_t animId);
BOOL IsSpellCastOrPrecastAnim(uint32_t animId);
BOOL IsSpellPrecastAnim(uint32_t animId);
BOOL IsUpperBodyAnim(uint32_t animId);
BOOL IsWeaponReadyAnim(uint32_t animId);
BOOL IsWeaponSpecialAnim(uint32_t animId);
BOOL IsJumpAnim(uint32_t animId);
BOOL IsJumpLandAnim(uint32_t animId);
BOOL IsFishingAnim(uint32_t animId);
BOOL IsRangedWeaponAnim(uint32_t animId);

namespace AnimationData {
    int32_t FindIdByBehaviorAndTier(uint32_t behavior, int32_t tier, uint32_t* anim);
}

/** What kind of animation an identifier names. */
namespace Units {
    BOOL IsWoundAnim(int32_t animId);
    BOOL IsWeaponAnimBehavior(uint32_t animId);
}
