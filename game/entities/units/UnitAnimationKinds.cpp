#include "game/entities/units/UnitAnimationKinds.h"
#include <cstdint>
#include <windows.h>
#include "game/data/dbc/DBClient.h"
#include "game/data/records/AnimationDataRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/units/Types.h"

BOOL IsEmoteAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_EMOTE_TALK:
        case ANIM_EMOTE_EAT:
        case ANIM_EMOTE_WORK:
        case ANIM_EMOTE_USE_STANDING:
        case ANIM_EMOTE_TALK_EXCLAMATION:
        case ANIM_EMOTE_TALK_QUESTION:
        case ANIM_EMOTE_BOW:
        case ANIM_EMOTE_WAVE:
        case ANIM_EMOTE_CHEER:
        case ANIM_EMOTE_DANCE:
        case ANIM_EMOTE_LAUGH:
        case ANIM_EMOTE_SLEEP:
        case ANIM_EMOTE_SIT_GROUND:
        case ANIM_EMOTE_RUDE:
        case ANIM_EMOTE_ROAR:
        case ANIM_EMOTE_KISS:
        case ANIM_EMOTE_CRY:
        case ANIM_EMOTE_CHICKEN:
        case ANIM_EMOTE_APPLAUD:
        case ANIM_EMOTE_SHOUT:
        case ANIM_EMOTE_FLEX:
        case ANIM_EMOTE_SHY:
        case ANIM_EMOTE_POINT:
        case ANIM_EMOTE_SALUTE:
        case ANIM_EMOTE_WORK_NO_SHEATHE:
        case ANIM_EMOTE_STUN_NO_SHEATHE:
        case ANIM_EMOTE_USE_STANDING_NO_SHEATHE:
        case ANIM_DRUID_BEAR_MAUL:
        case ANIM_EMOTE_YES:
        case ANIM_EMOTE_NO:
        case ANIM_EMOTE_TRAIN:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsSpellCastAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_SPELL:
        case ANIM_SPELL_CAST:
        case ANIM_SPELL_CAST_AREA:
        case ANIM_SPELL_CAST_DIRECTED:
        case ANIM_SPELL_CAST_OMNI:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsThrownWeaponAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_ATTACK_THROWN || (behavior > ANIM_HOLD_RIFLE && behavior <= ANIM_LOAD_THROWN)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsBowAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_ATTACK_BOW || behavior == ANIM_LOAD_BOW || behavior == ANIM_HOLD_BOW) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsRifleAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_ATTACK_RIFLE || behavior == ANIM_LOAD_RIFLE || behavior == ANIM_HOLD_RIFLE) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsMeleeAttackAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_COMBAT_CRITICAL:
        case ANIM_ATTACK_UNARMED:
        case ANIM_ATTACK_1H:
        case ANIM_ATTACK_2H:
        case ANIM_ATTACK_2HL:
        case ANIM_PARRY_UNARMED:
        case ANIM_PARRY_1H:
        case ANIM_PARRY_2H:
        case ANIM_PARRY_2HL:
        case ANIM_SHIELD_BLOCK:
        case ANIM_DODGE:
        case ANIM_BLOCK:
        case ANIM_SPECIAL_1H:
        case ANIM_SPECIAL_2H:
        case ANIM_SHIELD_BASH:
        case ANIM_ATTACK_1H_PIERCE:
        case ANIM_ATTACK_2H_LOOSE_PIERCE:
        case ANIM_ATTACK_OFF:
        case ANIM_ATTACK_OFF_PIERCE:
        case ANIM_KICK:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
        case ANIM_DRUID_CAT_POUNCE:
        case ANIM_DRUID_CAT_RIP:
        case ANIM_DRUID_CAT_RAKE:
        case ANIM_DRUID_CAT_RAVAGE:
        case ANIM_DRUID_CAT_CLAW:
        case ANIM_DRUID_CAT_COWER:
        case ANIM_DRUID_BEAR_SWIPE:
        case ANIM_DRUID_BEAR_BITE:
        case ANIM_DRUID_BEAR_MAUL:
        case ANIM_DRUID_BEAR_BASH:
        case ANIM_MUTILATE:
            return TRUE;
        default:
            return FALSE;
    }
}

void ApplyKitAnimFlags(SpellVisualKitRec::KIT_FLAGS kitFlags, uint32_t* playbackFlags) {
    if (!playbackFlags) {
        return;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
    }
}

BOOL IsFullBodyAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    switch (rec->m_behaviorID) {
        case ANIM_STAND:
        case ANIM_DEATH:
        case ANIM_STOP:
        case ANIM_WALK:
        case ANIM_RUN:
        case ANIM_DEAD:
        case ANIM_STAND_WOUND:
        case ANIM_COMBAT_WOUND:
        case ANIM_COMBAT_CRITICAL:
        case ANIM_SHUFFLE_LEFT:
        case ANIM_SHUFFLE_RIGHT:
        case ANIM_WALKBACKWARDS:
        case ANIM_JUMP_START:
        case ANIM_JUMP:
        case ANIM_JUMP_END:
        case ANIM_FALL:
        case ANIM_SWIM_IDLE:
        case ANIM_SWIM:
        case ANIM_SWIM_LEFT:
        case ANIM_SWIM_RIGHT:
        case ANIM_SWIM_BACKWARDS:
        case ANIM_RUN_RIGHT:
        case ANIM_RUN_LEFT:
        case ANIM_MOUNT_SPECIAL:
        case ANIM_KICK:
        case ANIM_STEALTH_WALK:
        case ANIM_STEALTH_STAND:
        case ANIM_BIRTH:
        case ANIM_DROWN:
        case ANIM_DROWNED:
        case ANIM_FLY:
        case ANIM_SPRINT:
        case ANIM_JUMP_LAND_RUN:
        case ANIM_HOVER:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsLocomotionAnimId(uint32_t animId) {
    switch (animId) {
        case ANIM_WALK:
        case ANIM_RUN:
        case ANIM_SHUFFLE_LEFT:
        case ANIM_SHUFFLE_RIGHT:
        case ANIM_WALKBACKWARDS:
        case ANIM_JUMP_START:
        case ANIM_JUMP:
        case ANIM_JUMP_END:
        case ANIM_SWIM:
        case ANIM_SWIM_LEFT:
        case ANIM_SWIM_RIGHT:
        case ANIM_SWIM_BACKWARDS:
        case ANIM_STEALTH_WALK:
        case ANIM_FLY:
        case ANIM_SPRINT:
        case ANIM_JUMP_LAND_RUN:
        case ANIM_STEALTH_RUN:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsMeleeOrReadyAnim(uint32_t animId) {
    if (IsMeleeAttackAnim(animId)) {
        return TRUE;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior < ANIM_READY_UNARMED || behavior > ANIM_READY_BOW) {
        return FALSE;
    }

    return TRUE;
}

BOOL IsSpellCastOrPrecastAnim(uint32_t animId) {
    if (IsSpellCastAnim(animId)) {
        return TRUE;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior < ANIM_READY_SPELL_DIRECTED || behavior > ANIM_READY_SPELL_OMNI) {
        return FALSE;
    }

    return TRUE;
}

BOOL IsSpellPrecastAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_READY_SPELL_DIRECTED && behavior <= ANIM_READY_SPELL_OMNI) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsUpperBodyAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_SPELL:
        case ANIM_STAND_WOUND:
        case ANIM_COMBAT_WOUND:
        case ANIM_COMBAT_CRITICAL:
        case ANIM_STUN:
        case ANIM_HANDS_CLOSED:
        case ANIM_ATTACK_UNARMED:
        case ANIM_ATTACK_1H:
        case ANIM_ATTACK_2H:
        case ANIM_ATTACK_2HL:
        case ANIM_PARRY_UNARMED:
        case ANIM_PARRY_1H:
        case ANIM_PARRY_2H:
        case ANIM_PARRY_2HL:
        case ANIM_SHIELD_BLOCK:
        case ANIM_READY_UNARMED:
        case ANIM_READY_1H:
        case ANIM_READY_2H:
        case ANIM_READY_2HL:
        case ANIM_READY_BOW:
        case ANIM_DODGE:
        case ANIM_SPELL_PRECAST:
        case ANIM_SPELL_CAST:
        case ANIM_SPELL_CAST_AREA:
        case ANIM_NPC_WELCOME:
        case ANIM_NPC_GOODBYE:
        case ANIM_BLOCK:
        case ANIM_ATTACK_BOW:
        case ANIM_FIRE_BOW:
        case ANIM_READY_RIFLE:
        case ANIM_ATTACK_RIFLE:
        case ANIM_READY_SPELL_DIRECTED:
        case ANIM_READY_SPELL_OMNI:
        case ANIM_SPELL_CAST_DIRECTED:
        case ANIM_SPELL_CAST_OMNI:
        case ANIM_BATTLE_ROAR:
        case ANIM_READY_ABILITY:
        case ANIM_SPECIAL_1H:
        case ANIM_SPECIAL_2H:
        case ANIM_SHIELD_BASH:
        case ANIM_EMOTE_TALK:
        case ANIM_EMOTE_EAT:
        case ANIM_EMOTE_WORK:
        case ANIM_EMOTE_USE_STANDING:
        case ANIM_EMOTE_TALK_EXCLAMATION:
        case ANIM_EMOTE_TALK_QUESTION:
        case ANIM_EMOTE_BOW:
        case ANIM_EMOTE_WAVE:
        case ANIM_EMOTE_CHEER:
        case ANIM_EMOTE_DANCE:
        case ANIM_EMOTE_LAUGH:
        case ANIM_EMOTE_SLEEP:
        case ANIM_EMOTE_SIT_GROUND:
        case ANIM_EMOTE_RUDE:
        case ANIM_EMOTE_ROAR:
        case ANIM_EMOTE_KISS:
        case ANIM_EMOTE_CRY:
        case ANIM_EMOTE_CHICKEN:
        case ANIM_EMOTE_APPLAUD:
        case ANIM_EMOTE_SHOUT:
        case ANIM_EMOTE_FLEX:
        case ANIM_EMOTE_SHY:
        case ANIM_EMOTE_POINT:
        case ANIM_ATTACK_1H_PIERCE:
        case ANIM_ATTACK_2H_LOOSE_PIERCE:
        case ANIM_ATTACK_OFF:
        case ANIM_ATTACK_OFF_PIERCE:
        case ANIM_SHEATH:
        case ANIM_HIP_SHEATH:
        case ANIM_LOAD_BOW:
        case ANIM_LOAD_RIFLE:
        case ANIM_ATTACK_THROWN:
        case ANIM_READY_THROWN:
        case ANIM_HOLD_BOW:
        case ANIM_HOLD_RIFLE:
        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN:
        case ANIM_EMOTE_SALUTE:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
        case ANIM_EATING_LOOP:
        case ANIM_USE_STANDING_LOOP:
        case ANIM_CHANNEL_CAST_DIRECTED:
        case ANIM_CHANNEL_CAST_OMNI:
        case ANIM_USE_STANDING_START:
        case ANIM_USE_STANDING_END:
        case ANIM_CREATURE_SPECIAL:
        case ANIM_FISHING_CAST:
        case ANIM_FISHING_LOOP:
        case ANIM_EMOTE_WORK_NO_SHEATHE:
        case ANIM_EMOTE_STUN_NO_SHEATHE:
        case ANIM_EMOTE_USE_STANDING_NO_SHEATHE:
        case ANIM_CUSTOM_0:
        case ANIM_CUSTOM_1:
        case ANIM_CUSTOM_2:
        case ANIM_CUSTOM_3:
        case ANIM_EMOTE_YES:
        case ANIM_EMOTE_NO:
        case ANIM_EMOTE_TRAIN:
        case ANIM_CUSTOM_SPELL_01:
        case ANIM_CUSTOM_SPELL_02:
        case ANIM_CUSTOM_SPELL_03:
        case ANIM_CUSTOM_SPELL_04:
        case ANIM_CUSTOM_SPELL_05:
        case ANIM_CUSTOM_SPELL_06:
        case ANIM_CUSTOM_SPELL_07:
        case ANIM_CUSTOM_SPELL_08:
        case ANIM_CUSTOM_SPELL_09:
        case ANIM_CUSTOM_SPELL_10:
        case ANIM_COWER:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsWeaponReadyAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_READY_UNARMED && behavior <= ANIM_READY_BOW) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsWeaponSpecialAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_SPECIAL_1H && (behavior <= ANIM_SPECIAL_2H || behavior == ANIM_SPECIAL_UNARMED)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsJumpAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_JUMP_START && (behavior <= ANIM_JUMP_END || behavior == ANIM_JUMP_LAND_RUN)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsJumpLandAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_JUMP_END || behavior == ANIM_JUMP_LAND_RUN) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsFishingAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_FISHING_CAST && behavior <= ANIM_FISHING_LOOP) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsRangedWeaponAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_ATTACK_BOW:
        case ANIM_ATTACK_RIFLE:
        case ANIM_LOAD_BOW:
        case ANIM_LOAD_RIFLE:
        case ANIM_ATTACK_THROWN:
        case ANIM_READY_THROWN:
        case ANIM_HOLD_BOW:
        case ANIM_HOLD_RIFLE:
        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN:
            return TRUE;
        default:
            return FALSE;
    }
}

int32_t AnimationData::FindIdByBehaviorAndTier(uint32_t behavior, int32_t tier, uint32_t* anim) {
    int32_t count = g_animationDataDB.GetNumRecords();

    if (static_cast<int32_t>(behavior) >= count) {
        return 0;
    }

    AnimationDataRec* records = g_animationDataDB.GetRecordByIndex(0);

    if (!tier && static_cast<int32_t>(behavior) >= 0) {
        AnimationDataRec* rec = &records[behavior];

        if (rec && rec->m_behaviorID == static_cast<int32_t>(behavior) && !rec->m_behaviorTier) {
            *anim = rec->m_id;
            return 1;
        }
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(behavior);

    if (rec && rec->m_behaviorTier) {
        *anim = behavior;
        return 1;
    }

    for (int32_t i = 0; i < count; i++) {
        AnimationDataRec* candidate = (i < 0 || i >= count) ? nullptr : &records[i];

        if (candidate->m_behaviorID == static_cast<int32_t>(behavior) && candidate->m_behaviorTier == tier) {
            *anim = candidate->m_id;
            return 1;
        }
    }

    return 0;
}

BOOL IsBirthAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_BIRTH || (behavior > ANIM_LAND && behavior <= ANIM_SUBMERGED)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsSubmergedDeathAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_DEATH_START && (behavior <= ANIM_DEATH_END || behavior == ANIM_DEATH_END_HOLD)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsCorpseAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior > ANIM_DEATH_END) {
        return behavior == ANIM_DEATH_END_HOLD;
    }

    if (behavior >= ANIM_DEATH_LOOP) {
        return TRUE;
    }

    return behavior == ANIM_DEAD || behavior == ANIM_DROWNED;
}

BOOL IsAirborneAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_JUMP_START && (behavior <= ANIM_FALL || behavior == ANIM_DEATH_LOOP)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsDyingAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior > ANIM_DROWN) {
        if (behavior < ANIM_DEATH_START || behavior > ANIM_DEATH_LOOP) {
            return FALSE;
        }
    } else if (behavior != ANIM_DROWN && behavior != ANIM_DEATH) {
        return FALSE;
    }

    return TRUE;
}

BOOL IsDeadOrDyingAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior > ANIM_DROWNED) {
        if (behavior < ANIM_DEATH_START || (behavior > ANIM_DEATH_END && behavior != ANIM_DEATH_END_HOLD)) {
            return FALSE;
        }
    } else if (behavior < ANIM_DROWN && behavior != ANIM_DEATH && behavior != ANIM_DEAD) {
        return FALSE;
    }

    return TRUE;
}

int32_t GetAnimBehaviorId(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        return rec->m_behaviorID;
    }

    return ANIM_COUNT;
}

BOOL Units::IsWoundAnim(int32_t animId) {
    AnimationDataRec* anim = g_animationDataDB.GetRecord(animId);
    return anim && anim->m_behaviorID >= ANIM_STAND_WOUND && anim->m_behaviorID <= ANIM_COMBAT_CRITICAL;
}

BOOL IsUnarmedAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_ATTACK_UNARMED:
        case ANIM_PARRY_UNARMED:
        case ANIM_READY_UNARMED:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
            return TRUE;

        default:
            return FALSE;
    }
}

BOOL Units::IsWeaponAnimBehavior(uint32_t animId) {
    AnimationDataRec* animation = g_animationDataDB.GetRecord(animId);
    int32_t behavior = animation ? animation->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_ATTACK_UNARMED:
        case ANIM_PARRY_UNARMED:
        case ANIM_READY_UNARMED:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
            return TRUE;

        default:
            return FALSE;
    }
}

BOOL IsSpecialIdleAnim(uint32_t animId) {
    if (IsSpellCastAnim(animId)) {
        return TRUE;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec && rec->m_behaviorID == ANIM_ATTACK_THROWN) {
        return TRUE;
    }

    rec = g_animationDataDB.GetRecord(animId);

    if (rec && rec->m_behaviorID == ANIM_ATTACK_BOW) {
        return TRUE;
    }

    return GetAnimBehaviorId(animId) == ANIM_ATTACK_RIFLE;
}
