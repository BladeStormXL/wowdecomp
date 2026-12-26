#include "game/entities/units/UnitAnimation.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/math/C3Vector.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/data/db2/Animations.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/EmotesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimationKinds.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/spells/NewerVisuals.h"
#include "game/spells/Spell_C.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/macros/UIMacros.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/camera/VehicleCamera_C.h"

static const EmoteRow* s_talkEmotes[TALKANIM_NUMTALKANIMS];

static const int32_t s_animCategoryFallbacks[ANIM_TIER_COUNT] = { ANIM_TIER_GROUND, ANIM_TIER_GROUND, ANIM_TIER_FLY, ANIM_TIER_GROUND, ANIM_TIER_GROUND };

BOOL Units::CanPlayTurnAnim(Unit unit) {
    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING)) {
        return FALSE;
    }

    if (unit.State().m_movement->IsSplineFlyerOrHoveringFlyingOrSwimming()) {
        return FALSE;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return FALSE;
    }

    uint32_t animId = Units::GetCurrentTorsoAnimId(unit);

    if (IsEmoteAnim(animId) || IsSpellCastAnim(animId) || IsThrownWeaponAnim(animId) || IsBowAnim(animId) || IsRifleAnim(animId) || (unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE))) {
        return FALSE;
    }

    return TRUE;
}

void Units::ProcessEmoteQueue(Unit unit) {
    if (unit.State().m_animation.m_emoteQueue[0].emoteID == -1) {
        return;
    }

    uint32_t index;

    for (index = 0; index < 4; index++) {
        if (unit.State().m_animation.m_emoteQueue[index].emoteID) {
            break;
        }
    }

    if (index == 4) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
        unit.State().m_animation.m_emoteQueue[0].emoteID = -1;
        return;
    }

    if (unit.State().m_animation.m_emoteQueue[index].delay > OsGetAsyncTimeMs()) {
        return;
    }

    const EmoteRow* emote = Emotes::Find(unit.State().m_animation.m_emoteQueue[index].emoteID);
    const int32_t anim = Emotes::AnimationOf(*emote);
    Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
    Units::ShowEmoteKitOnce(unit, *emote);
    unit.State().m_animation.m_emoteQueue[index].emoteID = 0;

    if (index < 3 && unit.State().m_animation.m_emoteQueue[index + 1].emoteID) {
        M2SequenceInfo info;
        info.Clear();
        unit->m_worldModel->GetSequenceInfo(anim, 0, info);
        unit.State().m_animation.m_emoteQueue[index + 1].delay += OsGetAsyncTimeMs() + info.m_duration + 500;
    } else {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
        unit.State().m_animation.m_emoteQueue[0].emoteID = -1;
    }
}

void Units::PlayFallLandAnimation(Unit unit, uint32_t oldFlags, int32_t jumping) {
    uint32_t landing = unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FALL_LAND_PENDING;
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FALL_LAND_PENDING;

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return;
    }

    if (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_EXIT_DELAY || unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_EXITING)) {
        return;
    }

    if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH) {
        Units::PlayBaseAnimation(unit, ANIM_DEATH_END, ANIM_PLAY_FLAGS::PLAY_NONE);
        return;
    }

    if (jumping || (oldFlags & MOVEMENTFLAG_FALLING_FAR) || landing) {
        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
            uint32_t flags = unit.State().m_movement->m_flags;

            if (!(flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPEND, 1);
                Units::PlayBaseAnimation(unit, ANIM_JUMP_END, ANIM_PLAY_FLAGS::PLAY_NONE);
                return;
            }

            if (!(flags & MOVEMENTFLAG_BACKWARD) && !(flags & MOVEMENTFLAG_WALKING) && !Units::IsRunning(unit)) {
                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPEND, 1);
                Units::PlayBaseAnimation(unit, ANIM_JUMP_LAND_RUN, ANIM_PLAY_FLAGS::PLAY_NONE);
                return;
            }
        }
    } else if (!((unit.State().m_movement->m_flags ^ oldFlags) & (MOVEMENTFLAG_HORIZONTAL_MOVE_MASK | MOVEMENTFLAG_DISABLE_GRAVITY))) {
        return;
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

BOOL Units::HasAnim466(Unit unit) {
    uint32_t animId = Units::ResolveAnimForModel(unit, ANIM_DEATH_START, nullptr);
    return unit->m_worldModel && unit->m_worldModel->HasSequence(animId);
}

BOOL Units::ChooseDeathAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags) {
    if (!Units::IsDeadOrAttachmentDying(unit)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::DEATH) == 0;
    }

    if (Units::IsSeatedInVehicle(unit) && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_PLAY_DEATH_ANIMATION)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::DEATH) == 0;
    }

    uint32_t kitPlaybackFlags = ANIM_PLAY_FLAGS::PLAY_NONE;

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        const SpellVisualKitRec* kit = effect->m_kitRec;

        if (kit && IsDeadOrDyingAnim(kit->m_animID)) {
            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
            }

            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
            }

            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
            }

            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
            }

            if (kitPlaybackFlags & ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION) {
                *anim = effect->m_kitRec->m_animID;

                if (playbackFlags) {
                    *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
                }

                return TRUE;
            }
        }
    }

    uint32_t torsoAnim = Units::GetCurrentTorsoAnimId(unit);

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH) && IsDeadOrDyingAnim(torsoAnim)) {
        return TRUE;
    }

    if (Units::HasAnim466(unit)) {
        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) || unit.State().m_movement->IsOnFallingSpline() || unit.State().m_movement->IsOnParabolicSpline()) {
            *anim = ANIM_DEATH_START;
        } else {
            *anim = ANIM_DEATH_END_HOLD;
        }

        return TRUE;
    }

    uint32_t moveFlags = unit.State().m_movement->m_flags;

    if ((!(moveFlags & MOVEMENTFLAG_FALLING) || !(moveFlags & MOVEMENTFLAG_FALLING_FAR)) && !IsDyingAnim(torsoAnim) && (selectionMask & ANIM_SELECTION_FLAGS::DEATH)) {
        *anim = (moveFlags & MOVEMENTFLAG_SWIMMING) ? ANIM_DROWNED : ANIM_DEAD;
    }

    return TRUE;
}

int32_t Units::GetSpellVisualKitAnim(Unit unit, uint32_t* anim, SpellVisualKitRec::KIT_FLAGS* kitFlags) {
    if (unit.State().m_animation.m_specialIdleAnim != INVALID_ANIMATION) {
        return 0;
    }

    bool casting = true;
    SpellRec spellRec;

    if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spellRec)) {
        casting = false;

        if (!g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spellRec)) {
            return 0;
        }
    }

    const SpellVisualRec* visual = GetSpellVisual(&spellRec);

    if (!visual) {
        return NewerVisuals::CastingAnim(&spellRec, casting, anim) ? 1 : 0;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(casting ? visual->m_precastKit : visual->m_channelKit);

    if (!kit) {
        return 0;
    }

    int32_t kitAnim;

    if (!casting || !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START) || (kitAnim = kit->m_startAnimID) <= 0) {
        kitAnim = kit->m_animID;

        if (kitAnim <= 0) {
            return 0;
        }
    }

    if (kitFlags) {
        *kitFlags = kit->m_flags;
    }

    *anim = kitAnim;
    return 1;
}

BOOL Units::ChooseSpellVisualKitAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags) {
    if ((!unit.Fields().unitChannelSpell && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) || !(unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE)) || Units::Mount(unit).m_model) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SPELL_VISUAL_KIT) == 0;
    }

    uint32_t kitAnim;
    SpellVisualKitRec::KIT_FLAGS kitFlags = SpellVisualKitRec::KIT_FLAGS::NONE;

    if (!Units::GetSpellVisualKitAnim(unit, &kitAnim, &kitFlags)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SPELL_VISUAL_KIT) == 0;
    }

    ApplyKitAnimFlags(kitFlags, playbackFlags);

    if (kitAnim == Units::GetCurrentTorsoAnimId(unit) && Units::GetCurrentTorsoAnimId(unit) != Units::GetCurrentBaseAnimId(unit)) {
        *anim = kitAnim;
        return TRUE;
    }

    if (kitAnim != Units::GetCurrentTorsoAnimId(unit)) {
        if (selectionMask & ANIM_SELECTION_FLAGS::SPELL_VISUAL_KIT) {
            *anim = kitAnim;
        }

        return TRUE;
    }

    if ((*playbackFlags & ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED) && (kitFlags & SpellVisualKitRec::KIT_FLAGS::REPEAT_CHANNEL_ANIMATION)) {
        *anim = kitAnim;
    }

    return TRUE;
}

BOOL Units::ChooseCombatAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags) {
    if (!(unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE)) || !unit.State().m_fight.m_combat.m_attacking.m_guid) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_COMBAT) == 0;
    }

    if (!(selectionMask & ANIM_SELECTION_FLAGS::COMBAT)) {
        return TRUE;
    }

    if (playbackFlags && (*playbackFlags & ANIM_PLAY_FLAGS::PLAY_KEEP_CURRENT_MELEE_ATTACK)) {
        uint32_t torsoAnim = Units::GetCurrentTorsoAnimId(unit);

        if (IsMeleeAttackAnim(torsoAnim)) {
            *anim = torsoAnim;
            return TRUE;
        }
    }

    int32_t meleeAnim = unit.State().m_animation.m_meleeAttackAnimId;

    if (meleeAnim == INVALID_ANIMATION) {
        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
            *anim = ANIM_SWIM_IDLE;
            return TRUE;
        }

        meleeAnim = Units::GetCombatReadyAnim(unit);
    }

    *anim = meleeAnim;
    return TRUE;
}

BOOL Units::ChooseShuffleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (!Units::CanPlayTurnAnim(unit)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SHUFFLE) == 0;
    }

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL) && (selectionMask & ANIM_SELECTION_FLAGS::SHUFFLE)) {
        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_LEFT) && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_LEFT)) {
            *anim = ANIM_SHUFFLE_RIGHT;
            return TRUE;
        }

        *anim = ANIM_SHUFFLE_LEFT;
    }

    return TRUE;
}

BOOL Units::ChooseStandStateAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (!(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_STAND_STATE) == 0;
    }

    uint32_t standAnim;

    switch (Units::GetClientStandState(unit)) {
        case UNIT_STANDING:
            switch (unit.State().m_animation.m_animStandState) {
                case UNIT_SITTING:
                    standAnim = ANIM_SIT_GROUND_UP;
                    break;
                case UNIT_SLEEPING:
                    standAnim = ANIM_SLEEP_UP;
                    break;
                case UNIT_KNEEL:
                    standAnim = ANIM_KNEEL_END;
                    break;
                default:
                    return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_STAND_STATE) == 0;
            }

            break;
        case UNIT_SITTING:
            standAnim = ((unit.State().m_animation.m_animStandState == UNIT_STANDING) || Units::GetCurrentTorsoAnimId(unit) == ANIM_SIT_GROUND_DOWN) ? ANIM_SIT_GROUND_DOWN : ANIM_SIT_GROUND;
            break;
        case UNIT_SLEEPING:
            standAnim = (unit.State().m_animation.m_animStandState != UNIT_STANDING) + ANIM_SLEEP_DOWN;

            if (standAnim == ANIM_COUNT) {
                return TRUE;
            }

            break;
        case UNIT_SITTINGCHAIRLOW:
            standAnim = ANIM_SIT_CHAIR_LOW;
            break;
        case UNIT_SITTINGCHAIRMEDIUM:
            standAnim = ANIM_SIT_CHAIR_MED;
            break;
        case UNIT_SITTINGCHAIRHIGH:
            standAnim = ANIM_SIT_CHAIR_HIGH;
            break;
        case UNIT_DEAD:
            if (unit.State().m_animation.m_animStandState == UNIT_DEAD) {
                return TRUE;
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING) {
                standAnim = ANIM_DROWNED;
            } else {
                standAnim = Units::HasAnim466(unit) ? ANIM_DEATH_END_HOLD : ANIM_DEAD;
            }

            break;
        case UNIT_KNEEL:
            standAnim = (unit.State().m_animation.m_animStandState != UNIT_STANDING) + ANIM_KNEEL_START;

            if (standAnim == ANIM_COUNT) {
                return TRUE;
            }

            break;
        default:
            return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_STAND_STATE) == 0;
    }

    if (selectionMask & ANIM_SELECTION_FLAGS::STAND_STATE) {
        *anim = standAnim;
    }

    return TRUE;
}

uint32_t Units::ChooseAnimation(Unit unit, uint32_t selectionMask, uint32_t* playbackFlags, BOOL* usedDefault) {
    uint32_t anim = ANIM_COUNT;

    if (Units::ChooseDeathAnim(unit, selectionMask, &anim, playbackFlags) || Units::ChooseSpecialIdleAnim(unit, selectionMask, &anim) || (unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->PickHighPriorityAnimation(selectionMask, &anim))) {
        return anim;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityCastingAnim()) {
        Units::ChooseSpellVisualKitAnim(unit, selectionMask, &anim, playbackFlags);
        return anim;
    }

    if (Units::ChooseSubmergeAnim(unit, selectionMask, &anim) || Units::ChooseFallAnim(unit, &anim) || Units::ChooseMovementAnim(unit, selectionMask, &anim) || Units::ChooseLootAnim(unit, selectionMask, &anim) || Units::ChooseSpellVisualKitAnim(unit, selectionMask, &anim, playbackFlags) || Units::ChooseCombatAnim(unit, selectionMask, &anim, playbackFlags) || Units::ChooseShuffleAnim(unit, selectionMask, &anim) || Units::ChooseRangedLoadAnim(unit, selectionMask, &anim) || Units::ChooseStandStateAnim(unit, selectionMask, &anim) || Units::ChooseEmoteAnim(unit, selectionMask, &anim) || (unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->ChooseSeatExitAnim(selectionMask, &anim))) {
        return anim;
    }

    if (unit.State().m_animation.m_pendingAnimId != INVALID_ANIMATION) {
        return unit.State().m_animation.m_pendingAnimId;
    }

    if (usedDefault) {
        *usedDefault = TRUE;
    }

    if (unit.State().m_animation.m_awaitingEndAnimId == INVALID_ANIMATION) {
        Units::ChooseDefaultAnim(unit, anim, 0);
    }

    return anim;
}

void Units::UpdateBaseAnimation(Unit unit, uint32_t playbackFlags, int32_t flags) {
    if (unit->m_worldModel && !unit->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    uint32_t anim = Units::ChooseAnimation(unit, flags, &playbackFlags, nullptr);

    if (anim == ANIM_COUNT) {
        if (Units::IsInVehicle(unit)) {
            Units::PlayBaseAnimation(unit, ANIM_STAND, playbackFlags);
        }
    } else {
        if (static_cast<int32_t>(anim) == unit.State().m_animation.m_pendingAnimId) {
            unit.State().m_animation.m_awaitingEndAnimId = anim;
        }

        Units::PlayBaseAnimation(unit, anim, playbackFlags);
    }

    if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) {
        if (Units::GetCurrentTorsoAnimId(unit) == ANIM_FLY && unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
            CGGameUI::ResetCamera(unit->m_obj->m_guid);
        }

        unit.State().m_animation.m_animStandState = Units::GetClientStandState(unit);
    }
}

void Units::PlayDeathAnimation(Unit unit, BOOL force) {
    if (!force && IsDeadOrDyingAnim(Units::GetCurrentTorsoAnimId(unit))) {
        return;
    }

    CMovement_C* movement = unit.State().m_movement;
    uint32_t anim = ANIM_DEATH_START;

    if (movement->m_flags & MOVEMENTFLAG_SWIMMING) {
        anim = ANIM_DROWN;
    } else if (movement->m_spline && movement->IsSplineFlyerOrHovering()) {
        C3Vector position(0.0f, 0.0f, 0.0f);
        position = unit.State().m_movement->GetDestination();
        float standHeight = Units::GetStandHeight(unit);
        int32_t liquidType;
        float liquidHeight;

        if (World::QueryLiquidStatus(&position, &liquidType, &liquidHeight) && !(liquidHeight - standHeight * 0.5f + 0.1f < position.z)) {
            anim = ANIM_DROWN;
        }
    }

    Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void Units::UpdateClientStandState(Unit unit, UNITSTANDSTATE standState) {
    if (Units::IsActivePlayer(unit)) {
        Players::SetClientStandState(Player::From(unit), standState);
    }

    if (unit.State().m_appearance->m_sheatheState && (Units::GetClientStandState(unit) != UNIT_STANDING) && Units::GetClientStandState(unit) != UNIT_SITTINGCHAIR) {
        Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
    }

    if (Units::GetClientStandState(unit) != unit.State().m_animation.m_animStandState) {
        switch (Units::GetClientStandState(unit)) {
            case UNIT_STANDING:
                if (unit.State().m_animation.m_animStandState == UNIT_SUBMERGED) {
                    if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                        CM2Model* model = unit->GetObjectModel();

                        if (model && model->IsLoaded(0, 0)) {
                            if (model->HasSequence(ANIM_BIRTH)) {
                                Units::PlayBaseAnimation(unit, ANIM_BIRTH, ANIM_PLAY_FLAGS::PLAY_NONE);
                            } else {
                                Units::PlayBaseAnimation(unit, ANIM_EMERGE, ANIM_PLAY_FLAGS::PLAY_NONE);
                            }
                        }
                    }

                    break;
                }

                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                break;
            case UNIT_DEAD:
                Units::ClearLockedTarget(unit);
                Units::PlayDeathAnimation(unit, 0);
                break;
            case UNIT_SUBMERGED:
                if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_SUBMERGE, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                break;
            default:
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                break;
        }

        unit.State().m_animation.m_animStandState = Units::GetClientStandState(unit);
    }

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }
}

uint32_t Units::ResolveAnimForModel(Unit unit, uint32_t animId, CM2Model* model) {
    int32_t currentTier = unit.State().m_animation.m_animTier;

    if (!(unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED)
        || (unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING)
        || !unit->GetObjectModel()
        || !unit->GetObjectModel()->IsLoaded(0, 0)) {
        return animId;
    }

    if (model) {
        if (!model->IsLoaded(0, 0)) {
            return animId;
        }
    } else {
        model = unit->GetObjectModel();
    }

    uint32_t result = static_cast<uint16_t>(animId);
    Animations::Fallbacks fallbacks(animId);

    while (!Animations::FindForm(fallbacks.Id(), currentTier, &result) || !model->IsSequenceLoaded(result)) {
        if (fallbacks.Next()) {
            continue;
        }

        if (Units::FindDefaultAnimForTier(unit, currentTier, &result)) {
            return result;
        }

        // A model that cannot even stand on the ground: it plays what it has in place of standing.
        if (currentTier == s_animCategoryFallbacks[currentTier]) {
            return ANIM_STAND;
        }

        currentTier = s_animCategoryFallbacks[currentTier];
        fallbacks = Animations::Fallbacks(animId);
    }

    return result;
}

void Units::PlayBaseAnimation(Unit unit, uint32_t animId, int32_t playbackFlags) {
    if (!(unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED)
        || (unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING)
        || !unit->GetObjectModel()
        || !unit->m_worldModel) {
        return;
    }

    if (!unit->GetObjectModel()->IsLoaded(0, 0) || !unit->m_worldModel->IsLoaded(0, 0)) {
        if (animId != INVALID_ANIMATION) {
            unit.State().m_animation.m_pendingAnimId = animId;
        }

        return;
    }

    unit.State().m_animation.m_pendingAnimId = INVALID_ANIMATION;

    if (Units::IsDeadOrAttachmentDying(unit) && !IsDeadOrDyingAnim(animId)) {
        return;
    }

    if (unit->GetObjectModel()->m_lastAnimTime || (Units::GetVehicleRec(unit) && unit.State().m_vehicle->IsRootBoneAnimPlaying())) {
        return;
    }

    uint32_t state = unit.State().m_animation.m_animFlags;

    if ((state & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_LIFT_OFF_OR_LAND | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_KNOCKDOWN)) && !IsDeadOrDyingAnim(animId) && !IsBirthAnim(animId)) {
        return;
    }

    if (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_ANIM_TIER_TRANSITION) {
        return;
    }

    if ((state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FULL_BODY_ACTION) && !IsDeadOrDyingAnim(animId) && !IsBirthAnim(animId)) {
        return;
    }

    uint32_t anim;

    if (playbackFlags & ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION) {
        anim = animId;
    } else {
        if (!(playbackFlags & ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) && (animId == ANIM_SPECIAL_1H || animId == ANIM_SPECIAL_2H)) {
            const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
            const CGUnitVirtualItem* offHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

            if (!mainHand && !offHand) {
                animId = ANIM_SPECIAL_UNARMED;
            } else if (Units::IsTwoHanded(mainHand) && !offHand) {
                animId = ANIM_SPECIAL_2H;
            } else {
                animId = ANIM_SPECIAL_1H;
            }
        }

        anim = (playbackFlags & ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS) ? animId : Units::ResolveAnimForModel(unit, animId, nullptr);
    }

    M2BoneSequenceInfo mount;
    M2BoneSequenceInfo base;
    M2BoneSequenceInfo torso;
    Units::GetCurrentAnimationInfo(unit, &mount, &base, &torso, 0);

    uint32_t previousAnim;
    BOOL hasTorso;

    if (torso.m_sequenceId != INVALID_ANIMATION) {
        previousAnim = torso.m_sequenceId;
        hasTorso = TRUE;
    } else {
        previousAnim = base.m_sequenceId;
        hasTorso = FALSE;
    }

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO) && IsMeleeAttackAnim(previousAnim) && IsMeleeAttackAnim(anim)) {
        Units::SetKeyBoneSequenceSpeed(unit, unit->m_worldModel, hasTorso ? unit.State().m_animation.m_splitBone : M2_KEY_BONE_NONE, 2.0f, 0);
        unit.State().m_animation.m_meleeAttackAnimId = anim;
        return;
    }

    uint32_t trail = unit.State().m_weapons.m_pendingWeaponTrailDuration;
    unit.State().m_animation.m_meleeAttackAnimId = INVALID_ANIMATION;

    if (trail) {
        Units::UpdateWeaponTrails(unit, &unit.State().m_weapons.m_pendingWeaponTrailColor, trail);
        unit.State().m_weapons.m_pendingWeaponTrailDuration = 0;
    }

    float speed = 1.0f;
    uint32_t time = 0;
    uint32_t variation = 0xFFFFFFFF;

    if (IsCorpseAnim(animId) && IsDeadOrDyingAnim(Units::GetCurrentTorsoAnimId(unit))) {
        unit->GetObjectModel()->GetBoneSequenceAnimId(M2_KEY_BONE_NONE, &variation);
    }

    M2SequenceInfo info;
    info.Clear();
    unit->GetObjectModel()->GetSequenceInfo(anim, 0, info);

    if (0.0f != info.m_moveSpeed && IsLocomotionAnimId(anim) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_TRANSLATION_MASK)) {
        speed = unit.State().m_movement->GetBaseSpeed(0) / fabsf(info.m_moveSpeed);

        if (info.m_duration) {
            M2BoneSequenceInfo current;
            unit->GetObjectModel()->GetBoneSequenceInfo(M2_KEY_BONE_NONE, current);
            M2SequenceInfo currentInfo;
            currentInfo.Clear();
            unit->GetObjectModel()->GetSequenceInfo(current.m_sequenceId, current.m_variationIndex, currentInfo);

            if (0.0f != currentInfo.m_moveSpeed && currentInfo.m_duration) {
                time = current.m_time * info.m_duration / currentInfo.m_duration % info.m_duration;
            }
        }
    }

    BOOL blend = !(playbackFlags & ANIM_PLAY_FLAGS::PLAY_NO_BLEND);
    BOOL blendMount = blend;
    BOOL blendTorso = blend;
    BOOL blendBase = blend;
    state = unit.State().m_animation.m_animFlags;
    uint32_t updateMount = state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT;
    M2BoneSequenceInfo mountSlot = mount;
    uint32_t updateBase = state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;
    M2BoneSequenceInfo baseSlot = base;
    uint32_t updateTorso = state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO;
    M2BoneSequenceInfo torsoSlot = torso;
    M2BoneSequenceInfo newSlot = {};
    newSlot.m_sequenceId = anim;
    newSlot.m_variationIndex = variation;
    newSlot.m_time = time;
    newSlot.m_speed = speed;
    BOOL keepBase = TRUE;
    BOOL keepTorso = TRUE;
    BOOL casting = (!unit.Fields().unitChannelSpell && (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING));
    BOOL split = Units::ShouldSplitTorsoAnimation(unit, anim, previousAnim);

    if (split && !updateTorso) {
        split = FALSE;
    }

    BOOL vehicleBoneAnim = (unit.State().m_animation.m_splitBone != -1 && Units::GetVehicleRec(unit) && unit.State().m_vehicle->IsBoneAnimPlaying(unit.State().m_animation.m_splitBone));

    if (IsWeaponSpecialAnim(anim) || IsDeadOrDyingAnim(anim) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT)) {
        split = FALSE;
        updateTorso = 0;
        updateBase = 1;
    }

    if (Units::Mount(unit).m_model) {
        if (IsFullBodyAnim(anim)) {
            mountSlot = newSlot;
            mountSlot.m_sequenceId = Units::ResolveAnimForModel(unit, anim, Units::Mount(unit).m_model);
        }

        if (!IsFullBodyAnim(anim) && IsUpperBodyAnim(anim)) {
            torsoSlot = newSlot;
            keepTorso = FALSE;
        }

        if (Units::Mount(unit).m_animBehaviorId != GetAnimBehaviorId(base.m_sequenceId)) {
            baseSlot.m_sequenceId = Units::ResolveAnimForModel(unit, Units::Mount(unit).m_animBehaviorId, unit->m_worldModel);
            baseSlot.m_speed = 1.0f;
            baseSlot.m_variationIndex = 0xFFFFFFFF;
            baseSlot.m_time = 0;
            blendBase = FALSE;
            keepBase = FALSE;
        }
    } else if (anim == ANIM_EMOTE_EAT) {
        keepTorso = FALSE;
        updateTorso = 1;
        torsoSlot = newSlot;
    } else if (anim == ANIM_EMOTE_WORK && (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
        keepTorso = FALSE;
        updateTorso = 1;
        updateBase = 0;
        torsoSlot = newSlot;
    } else if (split) {
        if ((IsEmoteAnim(anim) && anim != ANIM_EMOTE_DANCE) || (!casting && !IsMeleeOrReadyAnim(previousAnim) && !IsSpellCastOrPrecastAnim(previousAnim) && unit.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE)) {
            keepTorso = FALSE;
            updateTorso = 1;
            torsoSlot = newSlot;
        } else if (!IsLocomotionAnimId(anim) && !IsWeaponReadyAnim(anim) && anim) {
            keepTorso = FALSE;
            torsoSlot = newSlot;
            updateTorso = 1;

            if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
                baseSlot.m_sequenceId = Units::ResolveAnimForModel(unit, ANIM_SWIM_IDLE, nullptr);
                baseSlot.m_speed = 1.0f;
                baseSlot.m_variationIndex = 0xFFFFFFFF;
                baseSlot.m_time = 0;
                keepBase = FALSE;
            }
        } else {
            if (!hasTorso) {
                updateTorso = 1;
                torsoSlot = base;
                keepTorso = TRUE;
            }

            keepBase = FALSE;
            baseSlot = newSlot;
        }
    } else if (IsLocomotionAnimId(anim) && (IsMeleeAttackAnim(base.m_sequenceId) || IsSpellCastAnim(base.m_sequenceId))) {
        updateTorso = 1;
        torsoSlot = base;
        keepTorso = TRUE;
        keepBase = FALSE;
        baseSlot = newSlot;
    } else if (((IsMeleeOrReadyAnim(previousAnim) && (IsWeaponReadyAnim(anim) || !anim)) || (IsSpellCastOrPrecastAnim(previousAnim) && (IsSpellPrecastAnim(anim) || IsWeaponReadyAnim(anim) || !anim))) && hasTorso && !vehicleBoneAnim) {
        updateTorso = 1;
        keepBase = TRUE;
        torsoSlot.m_sequenceId = INVALID_ANIMATION;
        keepTorso = FALSE;
        baseSlot = torso;
    } else {
        keepBase = FALSE;
        baseSlot = newSlot;
    }

    if (unit.State().m_movement->IsSplineFlyerOrHovering() && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
        if (Units::OverrideAnimForFlying(unit, &baseSlot.m_sequenceId)) {
            keepBase = FALSE;
        }

        if (Units::OverrideAnimForFlying(unit, &torsoSlot.m_sequenceId)) {
            keepTorso = FALSE;
        }
    }

    if (IsWeaponSpecialAnim(anim) || IsDeadOrDyingAnim(anim) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT)) {
        updateTorso = 0;
        updateBase = 1;
        baseSlot = newSlot;
        keepBase = (IsCorpseAnim(anim) && IsDeadOrDyingAnim(Units::GetCurrentTorsoAnimId(unit))) ? TRUE : FALSE;
    }

    if (!IsDeadOrDyingAnim(anim) && Units::ApplyAttachmentAnimOverride(unit, &mount, &base, &torso, hasTorso, &mountSlot, &baseSlot, &torsoSlot, &keepBase, &keepTorso)) {
        updateBase = 1;

        if (hasTorso) {
            updateTorso = 1;
        }

        if (Units::Mount(unit).m_model) {
            uint32_t baseAnim = baseSlot.m_sequenceId;

            if (!IsFullBodyAnim(baseAnim) && IsUpperBodyAnim(baseAnim)) {
                torsoSlot = baseSlot;
                baseAnim = baseSlot.m_sequenceId;
                keepTorso = keepBase;
                updateTorso = 1;
            }

            if (GetAnimBehaviorId(baseAnim) != Units::Mount(unit).m_animBehaviorId) {
                baseSlot.m_sequenceId = Units::ResolveAnimForModel(unit, Units::Mount(unit).m_animBehaviorId, unit->m_worldModel);
                baseSlot.m_speed = 1.0f;
                baseSlot.m_variationIndex = 0xFFFFFFFF;
                baseSlot.m_time = 0;
                keepBase = FALSE;
                blendBase = FALSE;
            }
        }
    }

    if (Units::IsVehiclePassengerSeated(unit) && unit.Fields().unitFieldHealth > 0) {
        const VehicleSeatRec* seat = Units::GetPassengerSeatRec(unit);
        int32_t lowerAnim = unit.State().m_vehiclePassenger->GetLowerAnim(seat);

        if (lowerAnim != ANIM_COUNT) {
            bool moveBaseToTorso = true;

            if (updateTorso) {
                if (GetAnimBehaviorId(torsoSlot.m_sequenceId) || !unit.State().m_vehiclePassenger->GetUpperAnim(seat)) {
                    moveBaseToTorso = false;
                } else {
                    updateTorso = 0;
                }
            }

            if (moveBaseToTorso && GetAnimBehaviorId(baseSlot.m_sequenceId)) {
                torsoSlot = baseSlot;
                keepTorso = keepBase;
                updateTorso = 1;
            }

            baseSlot.m_sequenceId = lowerAnim;
            baseSlot.m_speed = 1.0f;
            baseSlot.m_variationIndex = 0xFFFFFFFF;
            baseSlot.m_time = 0;
            keepBase = FALSE;
        }
    }

    if (vehicleBoneAnim) {
        updateTorso = 0;
        previousAnim = INVALID_ANIMATION;
    }

    if (Units::Mount(unit).m_model && torsoSlot.m_sequenceId == static_cast<uint32_t>(Units::Mount(unit).m_animBehaviorId) && baseSlot.m_sequenceId == static_cast<uint32_t>(Units::Mount(unit).m_animBehaviorId)) {
        updateTorso = 0;
        previousAnim = INVALID_ANIMATION;
        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, unit.State().m_animation.m_splitBone, TRUE, FALSE, FALSE);
    }

    if (updateMount && Units::Mount(unit).m_model && mountSlot.m_sequenceId != INVALID_ANIMATION && (mount.m_sequenceId != mountSlot.m_sequenceId || fabsf(mount.m_speed - mountSlot.m_speed) > 0.01f)) {
        Units::SetKeyBoneSequence(unit, Units::Mount(unit).m_model, M2_KEY_BONE_NONE, mountSlot.m_sequenceId, mountSlot.m_variationIndex, mountSlot.m_time, mountSlot.m_speed, blendMount, 1, 0);
    }

    if (IsDeadOrDyingAnim(anim)) {
        updateTorso = 0;

        if (unit.State().m_animation.m_splitBone != -1) {
            Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, unit.State().m_animation.m_splitBone, TRUE, FALSE, FALSE);
            Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, unit.State().m_animation.m_splitBone, TRUE, TRUE, FALSE);
        }

        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, M2_KEY_BONE_NONE, TRUE, FALSE, FALSE);
    }

    if ((!updateBase || torsoSlot.m_sequenceId != INVALID_ANIMATION || baseSlot.m_sequenceId != torso.m_sequenceId) && updateTorso) {
        BOOL torsoBlend;

        if (torso.m_sequenceId == INVALID_ANIMATION && torsoSlot.m_sequenceId == base.m_sequenceId) {
            torsoBlend = FALSE;
            blendBase = TRUE;
        } else {
            torsoBlend = blendTorso;
        }

        Units::ProcessAnimationEvent(unit, &torsoSlot, torso.m_sequenceId, 1, previousAnim, torsoBlend, keepTorso);
    }

    if (updateBase) {
        Units::ProcessAnimationEvent(unit, &baseSlot, base.m_sequenceId, 0, previousAnim, blendBase, keepBase);
    }

    Units::UpdateHandItemAnimEffects(unit, (playbackFlags & ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON) != 0);
    Units::UpdateObjectEffectAnimationStates(unit);
}

void Units::CacheEmoteRecords() {
    s_talkEmotes[TALKANIM_TALK] = Emotes::FirstTalk(EMOTE_FLAGS::EMOTE_FLAG_TALK);
    s_talkEmotes[TALKANIM_QUESTION] = Emotes::FirstTalk(EMOTE_FLAGS::EMOTE_FLAG_QUESTION);
    s_talkEmotes[TALKANIM_EXCLAMATION] = Emotes::FirstTalk(EMOTE_FLAGS::EMOTE_FLAG_EXCLAMATION);
    s_talkEmotes[TALKANIM_SHOUT] = Emotes::FirstTalk(EMOTE_FLAGS::EMOTE_FLAG_SHOUT);
    s_talkEmotes[TALKANIM_LAUGH] = Emotes::FirstTalk(EMOTE_FLAGS::EMOTE_FLAG_LAUGH);
}

BOOL Units::ChooseRangedLoadAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (unit.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE || !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_RANGED_LOAD) == 0;
    }

    if (!(selectionMask & ANIM_SELECTION_FLAGS::RANGED_LOAD) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED)) {
        return TRUE;
    }

    *anim = ANIM_READY_UNARMED;
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return TRUE;
    }

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW: {
            *anim = ANIM_LOAD_BOW;
            return TRUE;
        }

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_GUN:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW: {
            *anim = ANIM_LOAD_RIFLE;
            return TRUE;
        }

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN: {
            *anim = ANIM_LOAD_THROWN;
            return TRUE;
        }

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_WAND: {
            *anim = ANIM_HOLD_THROWN;
            return TRUE;
        }

        default: {
            return TRUE;
        }
    }
}

bool Units::IsStandStateSplitBody(Unit unit) {
    bool result = false;

    switch (Units::GetClientStandState(unit)) {
        case UNIT_STANDING:
        case UNIT_SITTING:
        case UNIT_SITTINGCHAIRLOW:
        case UNIT_SITTINGCHAIRMEDIUM:
        case UNIT_SITTINGCHAIRHIGH:
            result = true;
            break;
    }

    return result;
}

UNITSTANDSTATE UnitBase::GetClientStandState(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return static_cast<UNITSTANDSTATE>(unit.Fields().standState);
}

BOOL Units::ChooseSpecialIdleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (!(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model || unit.State().m_animation.m_animStandState != UNIT_STANDSTATE_UNINITIALIZED) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::SPECIAL_IDLE_GUARD) == 0;
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SUPPRESS_SPECIAL_IDLE_ANIM) {
        return FALSE;
    }

    if (!unit->m_worldModel->HasSequence(ANIM_BIRTH)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
    }

    *anim = ANIM_BIRTH;
    return TRUE;
}

/// The emote of the state the unit is in; null when it has none, or drops it while the player talks to it.
static const EmoteRow* StateInForce(Unit unit) {
    const uint32_t state = unit.Fields().unitNpcEmotestate;
    const EmoteRow* emote = state ? Emotes::Find(state) : nullptr;

    if (emote && CGGameUI::m_interactTarget == unit->m_obj->m_guid && Emotes::Has(*emote, EMOTE_FLAGS::EMOTE_FLAG_SUPPRESS_STATE_ON_INTERACTION)) {
        return nullptr;
    }

    return emote;
}

BOOL Units::ChooseEmoteAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    uint32_t state = unit.State().m_animation.m_animFlags;

    if ((!(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model) && !(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO)) {
        return (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) == 0;
    }

    const EmoteRow* emote = StateInForce(unit);

    if (!emote) {
        return (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) == 0;
    }

    if (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) {
        *anim = Emotes::AnimationOf(*emote);
        uint32_t ofKit;

        // The kit may name the animation that goes with what it puts in the hands, for the models that have it.
        if (emote->visualKitId && NewerVisuals::KitAnim(emote->visualKitId, &ofKit) && unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0) && unit->m_worldModel->HasSequence(ofKit)) {
            *anim = ofKit;
        }
    }

    return TRUE;
}

/// Whether the unit can show what an emote names: an emote is over for who dies, is shown as dead or fights.
static bool CanShowEmoteKit(Unit unit) {
    return unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0) && !Units::IsDeadOrAttachmentDying(unit) && !(unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) && !Units::IsInCombat(unit)
        && !(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT);
}

/// How long the animation of the torso lasts, in the variation the model took.
static uint32_t TorsoAnimLength(Unit unit) {
    CM2Model* model = unit->m_worldModel;
    const int32_t split = unit.State().m_animation.m_splitBone;
    const uint32_t bone = split != -1 && model->GetBoneSequenceId(split) != INVALID_ANIMATION ? static_cast<uint32_t>(split) : M2_KEY_BONE_NONE;
    uint32_t variation = 0;
    uint32_t taken = model->GetBoneSequenceAnimId(bone, &variation);

    if (taken == INVALID_ANIMATION) {
        taken = model->GetBoneSequenceId(bone);
    }

    M2SequenceInfo info;
    info.Clear();
    model->GetSequenceInfo(taken, variation, info);
    return info.m_duration;
}

void Units::ShowEmoteKitOnce(Unit unit, const EmoteRow& emote) {
    if (!emote.visualKitId || g_spellVisualKitTable.Rows().empty() || !CanShowEmoteKit(unit)) {
        return;
    }

    // A model may take the animation up a few frames later, and the unit may have refused it: UpdateEmoteKit sees it play.
    constexpr uint32_t TAKEN_UP_MS = 500;
    RunningNewerVisuals::Emotes shown = NewerVisuals::EmotesOf(unit);
    shown.next = emote.visualKitId;
    shown.nextAnim = Units::ResolveAnimForModel(unit, Emotes::AnimationOf(emote), nullptr);
    shown.nextUntil = OsGetAsyncTimeMs() + TAKEN_UP_MS;
    shown.model = unit->m_worldModel;
    NewerVisuals::ShowEmotes(unit, shown);
}

void Units::UpdateEmoteKit(Unit unit) {
    if (g_spellVisualKitTable.Rows().empty()) {
        return;
    }

    RunningNewerVisuals::Emotes shown = NewerVisuals::EmotesOf(unit);

    if (!unit.Fields().unitNpcEmotestate && shown.Nothing()) {
        return;
    }

    const bool can = CanShowEmoteKit(unit);
    const EmoteRow* emote = can ? StateInForce(unit) : nullptr;
    shown.held = emote ? emote->visualKitId : 0;

    const uint32_t playing = Units::GetCurrentTorsoAnimId(unit);
    const uint32_t now = OsGetAsyncTimeMs();

    if (!can || (shown.next && playing != shown.nextAnim && static_cast<int32_t>(now - shown.nextUntil) >= 0)) {
        shown.next = 0;
    }

    if (shown.next && playing == shown.nextAnim) {
        shown.once = shown.next;
        shown.onceAnim = playing;
        shown.onceUntil = now + TorsoAnimLength(unit);
        shown.next = 0;
    } else if (!can || (shown.once != shown.next && (playing != shown.onceAnim || static_cast<int32_t>(now - shown.onceUntil) >= 0))) {
        // It is over with its animation. One that stands for an animation the model lacks may go on for ever: its own
        // length ends it. The next emote with the same kit takes it over as it is.
        shown.once = 0;
    }

    shown.model = unit->m_worldModel;
    NewerVisuals::ShowEmotes(unit, shown);
}

int32_t Units::FindDefaultAnimForTier(Unit unit, int32_t tier, uint32_t* anim) {
    uint32_t id;

    if (!Animations::FindForm(ANIM_STAND, tier, &id) || !unit->m_worldModel->HasSequence(id)) {
        return 0;
    }

    *anim = id;
    return 1;
}

int32_t Units::OverrideAnimForFlying(Unit unit, uint32_t* anim) {
    if (anim[0] == INVALID_ANIMATION) {
        return 0;
    }

    M2SequenceInfo info = {};
    unit->m_worldModel->GetSequenceInfo(anim[0], anim[1], info);

    if (info.m_animId && info.m_animId != ANIM_STAND_WOUND && info.m_animId != ANIM_READY_UNARMED) {
        return 0;
    }

    anim[0] = ANIM_HOVER;
    anim[1] = 0xFFFFFFFF;
    return 1;
}

BOOL Units::ChooseMovementAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    uint32_t moveFlags = unit.State().m_movement->m_flags;

    if (!(moveFlags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_MOVEMENT) == 0;
    }

    uint32_t state = unit.State().m_animation.m_animFlags;

    if (!(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL) || !(selectionMask & ANIM_SELECTION_FLAGS::MOVEMENT) || (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START) || (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_ANIM_TIER_TRANSITION)) {
        return TRUE;
    }

    if (moveFlags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
        if (moveFlags & MOVEMENTFLAG_STRAFE_MASK) {
            *anim = ANIM_SWIM_RIGHT - ((moveFlags & MOVEMENTFLAG_STRAFE_LEFT) != 0);
            return TRUE;
        }

        *anim = (moveFlags & MOVEMENTFLAG_BACKWARD) ? ANIM_SWIM_BACKWARDS : ANIM_SWIM;
        return TRUE;
    }

    if (Units::IsOnFlyingSpline(unit)) {
        *anim = ANIM_FLY;
        return TRUE;
    }

    if (moveFlags & MOVEMENTFLAG_BACKWARD) {
        *anim = ANIM_WALKBACKWARDS;
        return TRUE;
    }

    if (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) {
        *anim = ANIM_STEALTH_WALK;
        return TRUE;
    }

    float speed = unit.State().m_movement->GetBaseSpeed(0);

    if (speed >= 11.0f) {
        *anim = ANIM_SPRINT;
        return TRUE;
    }

    if (unit.State().m_movement->m_walkSpeed + unit.State().m_movement->m_walkSpeed < speed) {
        *anim = ANIM_RUN;
        return TRUE;
    }

    *anim = ANIM_WALK;
    return TRUE;
}

bool Units::AnimSuppressesMovement(Unit unit) {
    CM2Model* model = unit->m_worldModel;

    if (!model || !model->IsLoaded(0, 0)) {
        return false;
    }

    uint32_t anim;

    if (unit.State().m_animation.m_splitBone == -1 || (anim = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
        anim = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    if (anim > (ANIM_COUNT - 1)) {
        return false;
    }

    return Animations::StopsMovement(Units::GetCurrentTorsoAnimId(unit));
}

BOOL Units::ChooseSubmergeAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    uint32_t state = unit.State().m_animation.m_animFlags;

    if (state & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE)) {
        return TRUE;
    }

    if (!(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
    }

    uint32_t submerge;

    if (Units::GetClientStandState(unit) == UNIT_SUBMERGED) {
        submerge = (unit.State().m_animation.m_animStandState == UNIT_SUBMERGED) + ANIM_SUBMERGE;
    } else {
        if (unit.State().m_animation.m_animStandState != UNIT_SUBMERGED) {
            return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
        }

        submerge = ANIM_EMERGE;

        if (!unit->m_worldModel->HasSequence(ANIM_EMERGE)) {
            submerge = ANIM_BIRTH;
        }
    }

    if (!unit->m_worldModel->HasSequence(submerge)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
    }

    if (Units::GetCurrentTorsoAnimId(unit) != submerge && (selectionMask & ANIM_SELECTION_FLAGS::SUBMERGE)) {
        *anim = submerge;
    }

    return TRUE;
}

BOOL Units::ChooseFallAnim(Unit unit, uint32_t* anim) {
    int32_t falling = unit.State().m_movement->IsFalling();

    if (!falling) {
        return falling;
    }

    uint32_t current = (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) ? unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE) : 0xFFFFFFFF;
    *anim = IsAirborneAnim(current) ? ANIM_COUNT : ANIM_FALL;
    return TRUE;
}

void Units::ChooseDefaultAnim(Unit unit, uint32_t& anim, BOOL force) {
    CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger;

    if (passenger && passenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING && passenger->GetLowerAnim(passenger->m_seatRec) != ANIM_COUNT) {
        return;
    }

    if (unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START)) {
        return;
    }

    uint32_t torso = Units::GetCurrentTorsoAnimId(unit);

    if (!force && GetAnimBehaviorId(torso) == ANIM_SETTLE) {
        anim = torso;
        return;
    }

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
        anim = ANIM_SWIM_IDLE;
        return;
    }

    if (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) {
        anim = ANIM_STEALTH_STAND;
        return;
    }

    anim = unit.State().m_movement->IsSplineFlyerOrHovering() ? ANIM_HOVER : ANIM_STAND;
}

void Units::SetEmoteQueue(Unit unit, const QUESTGIVEREMOTENODE* list, uint32_t num) {
    unit.State().m_animation.m_emoteQueue[0].emoteID = -1;

    if (!num) {
        return;
    }

    uint32_t queued = 0;

    if (num > std::size(unit.State().m_animation.m_emoteQueue)) {
        num = static_cast<uint32_t>(std::size(unit.State().m_animation.m_emoteQueue));
    }

    for (uint32_t i = 0; i < num; i++) {
        if (list[i].emoteID) {
            const EmoteRow* emote = Emotes::Find(list[i].emoteID);

            if (emote && Emotes::ProcedureOf(*emote) == EMOTESPECPROC_NONE) {
                unit.State().m_animation.m_emoteQueue[queued].delay = list[i].delay;
                unit.State().m_animation.m_emoteQueue[queued].emoteID = list[i].emoteID;
                queued++;
            }
        }

        const EmoteRow* current = Emotes::Find(unit.State().m_animation.m_emoteQueue[i].emoteID);

        if (current && Emotes::AnimationOf(*current)) {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
            unit.State().m_appearance->m_previousSheatheState = unit.State().m_appearance->m_sheatheState;
        }
    }

    if (queued < 4) {
        unit.State().m_animation.m_emoteQueue[queued].emoteID = 0;
    }

    unit.State().m_animation.m_emoteQueue[0].delay += OsGetAsyncTimeMs();
}

BOOL Units::ChooseLootAnim(Unit unit, uint32_t selectionMask, uint32_t* animId) {
    if (Units::Mount(unit).m_model || !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || !Units::ShouldKneelForLoot(unit)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_LOOT) == 0;
    }

    uint32_t torso = Units::GetCurrentTorsoAnimId(unit);

    if (!Units::IsLooting(unit)) {
        if (torso != 188) {
            return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_LOOT) == 0;
        }

        if (selectionMask & ANIM_SELECTION_FLAGS::LOOT) {
            *animId = ANIM_LOOT_UP;
        }

        return TRUE;
    }

    if (!(selectionMask & ANIM_SELECTION_FLAGS::LOOT) || torso == 188 || torso == 50) {
        return TRUE;
    }

    *animId = ANIM_LOOT;
    return TRUE;
}

void Units::SetAnimType(Unit unit, uint8_t animTier) {
    if ((unit.State().m_animation.m_animTier == ANIM_TIER_GROUND) && (animTier == ANIM_TIER_FLY || animTier == ANIM_TIER_HOVER)) {
        Units::PlayBaseAnimation(unit, ANIM_TO_FLY, ANIM_PLAY_FLAGS::PLAY_NONE);
    } else if ((unit.State().m_animation.m_animTier == ANIM_TIER_FLY || unit.State().m_animation.m_animTier == ANIM_TIER_HOVER) && (animTier == ANIM_TIER_GROUND)) {
        Units::PlayBaseAnimation(unit, ANIM_TO_GROUND, ANIM_PLAY_FLAGS::PLAY_NONE);
    }

    unit.State().m_animation.m_animTier = animTier;
}

BOOL Packet_SMSG_STANDSTATE_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t standState = UNIT_STANDING;
    msg->Get(standState);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Units::UpdateClientStandState(player, static_cast<UNITSTANDSTATE>(standState));
    }

    return TRUE;
}

void Units::PlayEmoteAnimation(Unit unit, uint32_t emote) {
    const EmoteRow* rec = Emotes::Find(emote);

    if (!rec) {
        return;
    }

    int32_t anim = Emotes::AnimationOf(*rec);

    if (anim < 0 || anim >= ANIM_COUNT) {
        return;
    }

    if (Units::GetCurrentTorsoAnimId(unit) == static_cast<uint32_t>(anim)) {
        // Nothing to play: the unit stands and so does the emote, or it plays this already. Its kit is still to be shown.
        Units::ShowEmoteKitOnce(unit, *rec);
        return;
    }

    bool flight = anim == ANIM_LIFT_OFF || anim == ANIM_LAND;

    if (unit.Fields().unitChannelSpell || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) {
        return;
    }

    if (!flight && Units::IsInCombat(unit)) {
        return;
    }

    Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
    Units::ShowEmoteKitOnce(unit, *rec);
}

void Units::RequestTalkEmote(Unit unit, TALKANIMATION talkAnim) {
    STORM_ASSERT(talkAnim < TALKANIM_NUMTALKANIMS);

    if (!s_talkEmotes[talkAnim]) {
        return;
    }

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING) {
        return;
    }

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING) {
        return;
    }

    Units::PlayEmoteAnimation(unit, s_talkEmotes[talkAnim]->id);
}

void Units::PlayEmotes(Unit unit, const QUESTGIVEREMOTEQUEUE& emotes) {
    Units::SetEmoteQueue(unit, emotes.m_nodes, emotes.m_count);
}

BOOL Units::CanPlayEmoteAnim(Unit unit) {
    if (Units::IsDeadOrAttachmentDying(unit) || Units::IsDeadOrGhost(unit) || Units::GetClientStandState(unit) == UNIT_SUBMERGED) {
        return FALSE;
    }

    uint32_t flags = unit.State().m_movement->m_flags;

    if ((flags & MOVEMENTFLAG_FALLING) && (flags & MOVEMENTFLAG_FALLING_FAR)) {
        return FALSE;
    }

    if (Units::IsJumping(unit) || !(flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        return FALSE;
    }

    if (Units::IsLooting(unit) && Units::ShouldKneelForLoot(unit)) {
        return FALSE;
    }

    if (unit.Fields().unitChannelSpell || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING) || Units::IsInMelee(unit) || Units::CanPlayTurnAnim(unit)) {
        return FALSE;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT)) {
        return FALSE;
    }

    return (Units::GetClientStandState(unit) == UNIT_STANDING) && (unit.State().m_animation.m_animStandState == UNIT_STANDING);
}

BOOL Units::CanPlayEmote(Unit unit, const EmoteRow& emote, int32_t targeted, int32_t* standUp) {
    *standUp = 0;

    if (targeted && Emotes::Has(emote, EMOTE_FLAGS::EMOTE_FLAG_DISALLOW_TARGETED)) {
        return 0;
    }

    if (Emotes::Has(emote, EMOTE_FLAGS::EMOTE_FLAG_REQUIRES_STANDING) && (unit.Fields().standState != UNIT_STANDING)) {
        return 0;
    }

    if (Emotes::Has(emote, EMOTE_FLAGS::EMOTE_FLAG_DISALLOW_SWIMMING) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING)) {
        return 0;
    }

    if (Emotes::Has(emote, EMOTE_FLAGS::EMOTE_FLAG_DISALLOW_FLYING)) {
        CMoveSpline* spline = unit.State().m_movement->m_spline;

        if (spline && !(spline->flags & SPLINEFLAG_NO_SPLINE) && (spline->flags & SPLINEFLAG_FLYING)) {
            return 0;
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
            return 0;
        }
    }

    if (!Emotes::Has(emote, EMOTE_FLAGS::EMOTE_FLAG_ALLOW_SLEEPING_OR_DEAD)) {
        uint8_t standState = unit.Fields().standState;

        if (standState == UNIT_SLEEPING || standState == UNIT_DEAD) {
            return 0;
        }
    }

    if (Emotes::Has(emote, EMOTE_FLAGS::EMOTE_FLAG_STAND_UP_ON_ACTIVE_MOVEMENT) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
        *standUp = 1;
    }

    return 1;
}
