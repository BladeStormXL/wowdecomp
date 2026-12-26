#include "game/entities/units/UnitMoves.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerDeath.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMovePackets.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/input/InputControl.h"
#include "game/world/camera/Camera.h"

static const float MOUSE_LOOK_SEND_FACING_DELTA = 0.1f;

WOWGUID Units::s_activeMover;

WOWGUID Units::s_deferredClientControlUpdateGUID;

uint8_t Units::s_deferredClientControlUpdateState;

// Fall distances that play the injury sound and fall damage visual: past 13 yards for a
// living unit, from 70 yards for a dead one.
static const float FALL_INJURY_DISTANCE = 13.0f;

static const float FALL_INJURY_DISTANCE_DEAD = 70.0f;

void Units::OnCollideFallLand(Unit unit, uint32_t oldFlags, int32_t jumping) {
    Units::PlayFallLandAnimation(unit, oldFlags, jumping);

    if (!Units::IsClientControlled(unit) || unit.State().m_movement->IsSplineFlyerOrSwimmingOrSafeFalling()) {
        return;
    }

    float distance = unit.State().m_movement->GetDistanceFallen();

    if (distance >= FALL_INJURY_DISTANCE_DEAD || (distance > FALL_INJURY_DISTANCE && !Units::IsDeadOrGhost(unit))) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER) || (!(Player::From(unit).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_OUT_OF_BOUNDS) && unit.Fields().unitFieldHealth > 0)) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_INJURY_FALL, 1);
        }

        Units::HandleEnvironmentDamage(unit, ENVIRONMENTAL_DAMAGE_FALLING, 0, 0, 0);
    }
}

int32_t Units::OnCollideFallLandNotify(Unit unit, uint32_t time, uint32_t oldFlags, uint32_t oldFlags2, int32_t jumping) {
    Units::OnCollideFallLand(unit, oldFlags, jumping);
    int32_t sent = 0;

    if (((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING) || unit.State().m_movement->GetDistanceFallen() > 0.027777778f) && Units::SendMovementUpdate(unit, time, MSG_MOVE_FALL_LAND, 0.0f, 0, 0, 0xFF)) {
        sent = 1;
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_REPOP_ON_LANDING_PENDING) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_REPOP_ON_LANDING_PENDING;
        STORM_ASSERT(unit->IsA(TYPE_PLAYER));
        Players::HandleRepopRequest(Player::From(unit), true);
    }

    return sent;
}

void Units::OnCollideFallReset(Unit unit, uint32_t time) {
    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING) {
        Units::SendMovementUpdate(unit, time, CMSG_MOVE_FALL_RESET, 0.0f, 0, 0, 0xFF);
    }
}

void Units::SendSplineDone(Unit unit, uint32_t time, uint32_t splineId) {
    STORM_ASSERT(!Units::IsSplineMover(unit));
    STORM_ASSERT(Units::IsActiveMover(unit));

    CDataStore msg;
    [[maybe_unused]] int32_t allowedToSendMsg = Units::BuildMovementUpdate(unit, time, CMSG_MOVE_SPLINE_DONE, &msg, 0.0f, 0);
    STORM_ASSERT(allowedToSendMsg);
    msg.Put(splineId);
    msg.Finalize();
    ClientServices::Send2(&msg);
    unit.State().m_movement->UpdateHeartbeatTimerA(time);
    CGInputControl* input = CGInputControl::GetActive();
    input->UpdateHalted();
    input->UpdatePlayer(time, 1);
}

BOOL Units::IsActiveMover(Unit unit) {
    return unit->m_obj->m_guid == Units::s_activeMover;
}

bool Units::IsLocalClientControlled(Unit unit) {
    return unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOCAL_CLIENT_CONTROLLED;
}

void Units::RotateFacing(Unit unit, float delta) {
    unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(delta + unit.State().m_facing->m_smoothTarget.m_value);
    unit.State().m_facing->m_renderFacing = CMath::normalizeangle0to2pi_(delta + unit.State().m_facing->m_renderFacing);
}

bool Units::IsClientControlled(Unit unit) {
    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SPAWNING) && (unit.Fields().unitFieldFlags & (UNIT_FLAGS::UNIT_FLAG_REMOVE_CLIENT_CONTROL | UNIT_FLAGS::UNIT_FLAG_CONFUSED | UNIT_FLAGS::UNIT_FLAG_FLEEING))) {
        return false;
    }

    CGUnitData* other = &unit.Fields();
    uint32_t flags = other->unitFieldFlags;

    if (flags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) {
        const WOWGUID* controller = Units::GetOwnerGUID(unit);
        STORM_ASSERT(*controller != unit->m_obj->m_guid);
        Unit owner = Unit::Find(*controller);

        if (!owner || !(owner->m_obj->m_type & TYPE_PLAYER)) {
            return false;
        }

        return !(owner.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SERVER_CONTROLLED);
    }

    if (!(unit->m_obj->m_type & TYPE_PLAYER) || other->unitFieldCharmedby) {
        return false;
    }

    return !(flags & UNIT_FLAGS::UNIT_FLAG_SERVER_CONTROLLED);
}

bool Units::CanTurnWhileCasting(Unit unit) {
    if (unit.State().m_spells.m_castSpellId) {
        SpellRec spell;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell) && (spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_AI_DOESNT_FACE_TARGET)) {
            return false;
        }
    }

    return true;
}

void Units::OnFlightLocal(Unit unit, uint32_t eventTime, int32_t flying) {
    unit.State().m_movement->OnFlightLocal(eventTime, flying);

    if (flying) {
        Units::s_flightStatusTime = eventTime;
    }
}

void Units::ToggleRunModeLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnSetRunModeLocal(eventTime, unit.State().m_movement->m_flags & MOVEMENTFLAG_WALKING);
}

void Units::RequestRepopOnLanding(Unit unit) {
    STORM_ASSERT(unit->IsA(TYPE_PLAYER));

    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_REPOP_ON_LANDING_PENDING;
}

BOOL Units::IsFacingUnchangedSinceSent(Unit unit) {
    if (fabs(unit->GetRawFacing() - unit.State().m_sentMoves.m_lastSentFacing) < MOUSE_LOOK_SEND_FACING_DELTA) {
        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && !(unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
            return TRUE;
        }

        if (fabs(Units::GetPitch(unit) - unit.State().m_sentMoves.m_lastSentPitch) < MOUSE_LOOK_SEND_FACING_DELTA) {
            return TRUE;
        }
    }

    return FALSE;
}

void Units::OnCollideFalling(Unit unit) {
    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING_FAR) || unit.Fields().unitFieldHealth <= 0) {
        return;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return;
    }

    if (Units::IsInVehicle(unit)) {
        return;
    }

    Units::PlayBaseAnimation(unit, ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void Units::OnSetRawFacingLocal(Unit unit, uint32_t eventTime, float facing) {
    Units::OnMovementInitiated(unit, true, true);

    unit.State().m_movement->OnSetRawFacingLocal(eventTime, facing);

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING && (unit->m_obj->m_type & TYPE_PLAYER)) {
        Players::ChangeStandState(Player::From(unit), UNIT_STANDING);
    }
}

void Units::OnSetPitchLocal(Unit unit, uint32_t eventTime, float pitch) {
    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnSetPitchLocal(eventTime, pitch);
}

int32_t Units::ClampRawAngleToLegalFacingRange(Unit unit, float& angle) {
    float min;
    float max;

    if (!unit.State().m_movement->ComputeLegalRawFacingRange(min, max)) {
        return 0;
    }

    float wrapped = angle;
    CMovement_C::WrapFacingToRange(wrapped, min, max);

    if (wrapped < min) {
        angle = min;
        return 1;
    }

    if (max < wrapped) {
        angle = max;
        return 1;
    }

    return 0;
}

void Units::OnTurnToAngleLocal(Unit unit, uint32_t eventTime, float facing) {
    Units::OnMovementInitiated(unit, true, true);

    unit.State().m_movement->OnTurnToAngleLocal(eventTime, facing);

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING && (unit->m_obj->m_type & TYPE_PLAYER)) {
        Players::ChangeStandState(Player::From(unit), UNIT_STANDING);
    }
}

void Units::OnPitchToAngleLocal(Unit unit, uint32_t eventTime, float pitch) {
    Units::OnMovementInitiated(unit, true, true);

    unit.State().m_movement->OnPitchToAngleLocal(eventTime, pitch);

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING && (unit->m_obj->m_type & TYPE_PLAYER)) {
        Players::ChangeStandState(Player::From(unit), UNIT_STANDING);
    }
}

void Units::OnFallLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnFallLocal(eventTime);
}

void Units::ChangeStandState(Unit unit, UNITSTANDSTATE standState) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        Players::ChangeStandState(Player::From(unit), standState);
    }
}

void Units::OnMoveStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnMoveStopLocal(eventTime);
}

void Units::OnStrafeStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnStrafeStopLocal(eventTime);
}

void Units::OnAscendDescendStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnAscendDescendStopLocal(eventTime);
}

void Units::OnTurnStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnTurnStopLocal(eventTime);
}

void Units::OnMoveStartLocal(Unit unit, uint32_t eventTime, int32_t forward) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnMoveStartLocal(eventTime, forward);
}

void Units::OnStrafeStartLocal(Unit unit, uint32_t eventTime, int32_t left) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnStrafeStartLocal(eventTime, left);
}

void Units::OnAscendDescendStartLocal(Unit unit, uint32_t eventTime, int32_t ascend) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnAscendDescendStartLocal(eventTime, ascend);
}

void Units::OnTurnStartLocal(Unit unit, uint32_t eventTime, int32_t left) {
    SpellRec spell;

    if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_INTERRUPT_ON_TURN) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsAutoTracking(unit)) {
        Spell_C_CancelChannelSpell(unit.Fields().unitChannelSpell);
    }

    STORM_ASSERT(!Units::IsStunned(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnTurnStartLocal(eventTime, left);
}

void Units::OnPitchStartLocal(Unit unit, uint32_t eventTime, int32_t up) {
    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnPitchStartLocal(eventTime, up);
}

void Units::OnPitchStopLocal(Unit unit, uint32_t eventTime) {
    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnPitchStopLocal(eventTime);
}

void Units::TryJumpOrAscend(Unit unit, uint32_t eventTime) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, false, false);

    const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);
    const CreatureModelRow* modelRec = displayRec ? CreatureLooks::ModelOf(*displayRec) : nullptr;

    if ((modelRec && (modelRec->flags & CreatureModelDataRec::MODEL_FLAGS::CAN_JUMP_IN_PLACE_AS_MOUNT)) || Units::Mount(unit).m_displayId <= 0 || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING) || (Units::GetCanFly(unit)) || ((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) && !unit.State().m_movement->IsGravityDisabled())) {
        unit.State().m_movement->OnJumpLocal(eventTime);
        return;
    }

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || Units::IsDeepInLiquid(unit)) {
        return;
    }

    if (Units::IsActivePlayer(unit)) {
        unit->OnSpecialMountAnim();
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_MOUNT_SPECIAL_ANIM));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Units::SendTimeSkip(Unit unit, uint32_t skip) {
    STORM_ASSERT(Units::IsActiveMover(unit));

    if (unit.State().m_movement->IsSplineMover() || (unit.State().m_movement->m_flags & MOVEMENTFLAG_ONTRANSPORT)) {
        return;
    }

    CDataStore msg;
    SmartGUID guid;
    guid.m_guid = unit->m_obj->m_guid.m_guid;
    (msg.Put(static_cast<uint32_t>(CMSG_MOVE_TIME_SKIPPED)) << guid).Put(skip);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

BOOL Units::IsAllowedToSendMessage(Unit unit, uint32_t msgId) {
    if (unit->m_obj->m_guid != Units::s_activeMover) {
        return FALSE;
    }

    if (!unit.State().m_movement->IsSplineMover() || IsMessageAllowedWhileOnSpline(msgId)) {
        return TRUE;
    }

    return FALSE;
}

int32_t Units::BuildMovementUpdate(Unit unit, uint32_t time, uint32_t msgId, CDataStore* msg, float value, uint32_t index) {
    msg->Put(msgId);
    SmartGUID guid;
    guid.m_guid = unit->m_obj->m_guid.m_guid;
    *msg << guid;

    if (AckMessageNeedsIndex(msgId)) {
        msg->Put(index);
    }

    if (!IsAckMessage(msgId) && !Units::IsAllowedToSendMessage(unit, msgId)) {
        return 0;
    }

    unit.State().m_movement->WriteMovementStatusToPacket(msgId, time, msg);

    if (Units::AckMessageHasValue(msgId)) {
        msg->Put(value);
    }

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ONTRANSPORT)) {
        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) {
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING;
        } else {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING;
        }
    }

    return 1;
}

int32_t Units::SendMovementUpdate(Unit unit, uint32_t time, uint32_t messageId, float value, uint32_t index, uint64_t transport, uint8_t seat) {
    STORM_ASSERT(messageId < NUM_MSG_TYPES);

    CDataStore msg;
    unit.State().m_sentMoves.m_lastSentFacing = unit->GetRawFacing();

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) || (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
        unit.State().m_sentMoves.m_lastSentPitch = Units::GetPitch(unit);
    }

    if (!Units::BuildMovementUpdate(unit, time, messageId, &msg, value, index)) {
        return 0;
    }

    if (messageId == CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE) {
        SmartGUID transportGuid;
        transportGuid.m_guid = transport;
        msg << transportGuid;
        msg.Put(seat);
    }

    CMovement_C* movement = unit.State().m_movement;

    if (movement->m_flags & MOVEMENTFLAG_TURN_MASK) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN;
    }

    if (movement->m_flags & MOVEMENTFLAG_PITCH_MASK) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH;
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    unit.State().m_movement->UpdateHeartbeatTimerA(time);
    return 1;
}

int32_t Units::HandleFloodsafeTurnEvent(Unit unit, uint32_t time, uint32_t msgId) {
    if (msgId != MSG_MOVE_STOP_TURN) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = msgId;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[0] = time;
        return 0;
    }

    if (!unit.State().m_sentMoves.m_floodsafeTurnPitch[2] || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN)) {
        Units::SendMovementUpdate(unit, time, MSG_MOVE_STOP_TURN, 0.0f, 0, 0, 255);
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
        return 1;
    }

    if (Units::IsFacingUnchangedSinceSent(unit)) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
        return 0;
    }

    Units::SendMovementUpdate(unit, time, MSG_MOVE_SET_FACING, 0.0f, 0, 0, 255);
    unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    return 1;
}

int32_t Units::HandleFloodsafePitchEvent(Unit unit, uint32_t time, uint32_t msgId) {
    if (msgId != MSG_MOVE_STOP_PITCH) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = msgId;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[1] = time;
        return 0;
    }

    if (!unit.State().m_sentMoves.m_floodsafeTurnPitch[3] || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH)) {
        Units::SendMovementUpdate(unit, time, MSG_MOVE_STOP_PITCH, 0.0f, 0, 0, 255);
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
        return 1;
    }

    if (Units::IsFacingUnchangedSinceSent(unit)) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
        return 0;
    }

    Units::SendMovementUpdate(unit, time, MSG_MOVE_SET_PITCH, 0.0f, 0, 0, 255);
    unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
    return 1;
}

void Units::UpdateFloodsafeMoveEvents(Unit unit, uint32_t time) {
    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[2] && time - unit.State().m_sentMoves.m_floodsafeTurnPitch[0] > 100) {
        Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[2], 0.0f, 0, 0, 255);
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    }

    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[3] && time - unit.State().m_sentMoves.m_floodsafeTurnPitch[1] > 100) {
        Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[3], 0.0f, 0, 0, 255);
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
    }
}

int32_t Units::FlushFloodsafeMoveEvents(Unit unit, uint32_t time) {
    int32_t sent = 0;

    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[2]) {
        if (Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[2], 0.0f, 0, 0, 255)) {
            sent = 1;
        }

        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    }

    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[3]) {
        if (Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[3], 0.0f, 0, 0, 255)) {
            sent = 1;
        }

        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
    }

    return sent;
}

BOOL Units::IsBelowHalfBaseSpeed(Unit unit) {
    return unit.State().m_movement->m_walkSpeed + unit.State().m_movement->m_walkSpeed < unit.State().m_movement->GetBaseSpeed(0);
}

void Units::CancelRangedMode(Unit unit) {
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;

    if (!Units::s_trackingType) {
        Units::ClearTrackingTarget(unit, false, true);
    }

    CM2Model* ammoModel = unit.State().m_appearance->m_ammoModel;

    if (ammoModel && ammoModel->m_attachParent) {
        ammoModel->DetachFromParent();
    }

    CM2Model* model = unit.State().m_appearance->m_rangedWeaponModel;

    if (model && model->IsLoaded(0, 0) && model->GetBoneSequenceId(M2_KEY_BONE_NONE) != ANIM_ITEM_BOWRELEASE) {
        unit.State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

void Units::MoveEventHappened(Unit unit, uint32_t msgId) {
    switch (msgId) {
        case MSG_MOVE_START_FORWARD:
        case MSG_MOVE_START_BACKWARD:
        case MSG_MOVE_START_STRAFE_LEFT:
        case MSG_MOVE_START_STRAFE_RIGHT:
        case MSG_MOVE_START_SWIM:
        case MSG_MOVE_START_SWIM_CHEAT:
        case MSG_MOVE_START_ASCEND:
        case MSG_MOVE_START_DESCEND:
            Units::CancelRangedMode(unit);
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            break;

        case MSG_MOVE_STOP:
        case MSG_MOVE_STOP_STRAFE:
        case MSG_MOVE_START_TURN_LEFT:
        case MSG_MOVE_START_TURN_RIGHT:
        case MSG_MOVE_STOP_TURN:
        case MSG_MOVE_TELEPORT:
        case MSG_MOVE_TELEPORT_ACK:
        case MSG_MOVE_STOP_SWIM:
        case MSG_MOVE_TOGGLE_COLLISION_CHEAT:
        case CMSG_FORCE_MOVE_ROOT_ACK:
        case MSG_MOVE_ROOT:
        case SMSG_MOVE_SPLINE_ROOT:
        case MSG_MOVE_STOP_SWIM_CHEAT:
        case MSG_MOVE_STOP_ASCEND:
        case MSG_MOVE_UPDATE_CAN_FLY:
        case CMSG_MOVE_GRAVITY_DISABLE_ACK:
        case CMSG_MOVE_GRAVITY_ENABLE_ACK:
        case SMSG_MOVE_SPLINE_DISABLE_GRAVITY:
        case SMSG_MOVE_SPLINE_ENABLE_GRAVITY:
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            break;

        case MSG_MOVE_JUMP:
            Units::CancelRangedMode(unit);
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPSTART, 1);

            if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                Units::PlayBaseAnimation(unit, ANIM_JUMP_START, ANIM_PLAY_FLAGS::PLAY_NONE);
            }

            break;

        case MSG_MOVE_SET_RUN_MODE:
        case MSG_MOVE_SET_WALK_MODE:
        case CMSG_FORCE_RUN_SPEED_CHANGE_ACK:
        case CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK:
        case CMSG_FORCE_SWIM_SPEED_CHANGE_ACK:
        case CMSG_FORCE_WALK_SPEED_CHANGE_ACK:
        case CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK:
        case CMSG_FORCE_FLIGHT_SPEED_CHANGE_ACK:
        case CMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE_ACK:
            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) {
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            }

            break;

        case CMSG_MOVE_KNOCK_BACK_ACK:
            if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                Units::PlayBaseAnimation(unit, ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_NONE);
            }

            break;

        case CMSG_MOVE_SET_CAN_FLY_ACK:
            if (!(Units::GetCanFly(unit))) {
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
            }

            break;

        case CMSG_MOVE_SET_FLY:
            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
                Units::ResetSmoothFacing(unit);

                if (Units::GetCurrentTorsoAnimId(unit) == ANIM_FALL || Units::GetCurrentMountAnimId(unit) == ANIM_FALL) {
                    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                    break;
                }

                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPSTART, 1);

                if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_JUMP_START, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
            } else {
                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPEND, 1);

                if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_JUMP_LAND_RUN, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
            }

            break;
    }
}

int32_t Units::ProcessLocalMoveEvent(Unit unit, uint32_t eventTime, uint32_t msgId, bool send, float value, uint32_t index, uint64_t transport, uint8_t seat) {
    Units::UpdateObjectEffectMovementStates(unit);

    switch (msgId) {
        case MSG_MOVE_STOP:
        case MSG_MOVE_STOP_STRAFE:
        case MSG_MOVE_START_TURN_LEFT:
        case MSG_MOVE_START_TURN_RIGHT:
        case MSG_MOVE_STOP_TURN:
        case MSG_MOVE_SET_RUN_MODE:
        case MSG_MOVE_SET_WALK_MODE:
        case MSG_MOVE_SET_TURN_RATE_CHEAT:
        case MSG_MOVE_SET_TURN_RATE:
        case MSG_MOVE_TOGGLE_COLLISION_CHEAT:
        case MSG_MOVE_SET_FACING:
        case MSG_MOVE_SET_PITCH_RATE_CHEAT:
        case MSG_MOVE_SET_PITCH_RATE:
            break;

        case MSG_MOVE_START_PITCH_UP:
        case MSG_MOVE_START_PITCH_DOWN:
        case MSG_MOVE_STOP_PITCH:
        case MSG_MOVE_SET_PITCH:
            if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && !(unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
                return 0;
            }

            break;

        default:
            if (!IsAckMessage(msgId) && (Units::GetClientStandState(unit) != UNIT_STANDING)) {
                Units::ChangeStandState(unit, UNIT_STANDING);
            }

            break;
    }

    int32_t sent = 0;

    if (send) {
        STORM_ASSERT(msgId != MSG_NULL_ACTION);
        if (msgId >= MSG_MOVE_START_TURN_LEFT && msgId <= MSG_MOVE_STOP_TURN && (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_TURNING)) {
            sent = Units::HandleFloodsafeTurnEvent(unit, eventTime, msgId);
        } else if (msgId >= MSG_MOVE_START_PITCH_UP && msgId <= MSG_MOVE_STOP_PITCH && (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_PITCHING)) {
            sent = Units::HandleFloodsafePitchEvent(unit, eventTime, msgId);
        } else if ((msgId == MSG_MOVE_SET_FACING || msgId == MSG_MOVE_SET_PITCH) && Units::IsFacingUnchangedSinceSent(unit)) {
            sent = 0;
        } else {
            if (Units::SendMovementUpdate(unit, eventTime, msgId, value, index, transport, seat)) {
                sent = 1;
            }

            if (Units::FlushFloodsafeMoveEvents(unit, eventTime)) {
                sent = 1;
            }
        }
    }

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        switch (msgId) {
            case MSG_MOVE_TELEPORT_ACK:
                CGInputControl::GetActive()->UpdateHalted();
                CGInputControl::GetActive()->UpdatePlayer(eventTime, 1);
                unit.State().m_water.m_nextBreathCheckTime = OsGetAsyncTimeMs();

                if (Units::IsAutoTracking(unit)) {
                    Units::ClearTrackingTarget(unit, false, true);
                }

                if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
                    CGGameUI::ResetCamera(unit->m_obj->m_guid);
                }

                break;

            case CMSG_FORCE_MOVE_ROOT_ACK:
            case CMSG_FORCE_MOVE_UNROOT_ACK:
                CGInputControl::GetActive()->UpdatePlayer(eventTime, 1);

                if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
                    Units::HandlePendingTrackEvents(unit);
                }

                break;

            case MSG_MOVE_STOP:
            case MSG_MOVE_STOP_STRAFE:
                if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
                    Units::HandlePendingTrackEvents(unit);
                }

                break;

            case CMSG_MOVE_SET_FLY:
                CGInputControl::GetActive()->UpdatePlayer(eventTime, 1);
                break;
        }
    }

    Units::MoveEventHappened(unit, msgId);
    return sent;
}

int32_t Units::SendMovementUpdate(Unit unit, uint32_t messageId) {
    return Units::SendMovementUpdate(unit, CMovement_C::GetCurrUpdateTime(), messageId, 0.0f, 0, 0, 0xFF);
}

void Units::SetActiveMover(uint64_t guid) {
    if (Units::s_activeMover.m_guid == guid) {
        return;
    }

    uint32_t now = OsGetAsyncTimeMs();
    Unit oldMover = Unit::Find(Units::s_activeMover);

    if (oldMover) {
        if (oldMover->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE) {
            Units::ClearTrackingTarget(oldMover, false, true);
        }

        oldMover.State().m_movement->m_flags &= ~MOVEMENTFLAG_STATUS_APPLIED;

        if (Units::s_activeMover != ClntObjMgrGetActivePlayer()) {
            oldMover.State().m_movement->m_flags &= ~MOVEMENTFLAG_ONTRANSPORT;
        }

        if (!oldMover.State().m_movement->m_spline || (oldMover.State().m_movement->m_spline->flags & SPLINEFLAG_NO_SPLINE)) {
            oldMover.State().m_movement->OnUnsetActiveMover();

            if (Units::IsActivePlayer(oldMover)) {
                Units::SendMovementUpdate(oldMover, CMSG_MOVE_NOT_ACTIVE_MOVER);
            }
        }
    }

    Units::s_activeMover = WOWGUID{ guid };

    if (guid) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SET_ACTIVE_MOVER));
        msg.Put(guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (mover) {
        if (Units::s_activeMover != ClntObjMgrGetActivePlayer()) {
            Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

            if (player.State().m_movement->m_flags & MOVEMENTFLAG_ONTRANSPORT) {
                mover.State().m_movement->m_flags |= MOVEMENTFLAG_ONTRANSPORT;
            }
        }

        mover.State().m_movement->OnSetActiveMover();
        CGInputControl::GetActive()->UpdatePlayer(now, 1);
    }

    CVehiclePassenger_C::OnSetActiveMover(mover);
}

void Units::OnMovementInitiated(Unit unit, bool clearTracking, bool keepLoot) {
    if (clearTracking && unit->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE && !(Units::s_trackingFlags & TRACKING_FLAG_SELF_MOVE)) {
        Units::ClearTrackingTarget(unit, false, true);
    }

    if (!keepLoot && unit->m_obj->m_guid == Units::s_activeMover) {
        Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (player && Units::IsLooting(player)) {
            CGGameUI::CloseLoot(true, true, false);
        }
    }
}

void Units::InitActiveMover(const WOWGUID& guid) {
    Units::s_activeMover = guid;

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SET_ACTIVE_MOVER));
    msg.Put(Units::s_activeMover.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);

    uint32_t time = OsGetAsyncTimeMs();
    CGInputControl::GetActive()->UpdatePlayer(time, 1);
    Unit unit = Unit::Find(Units::s_activeMover);
    STORM_ASSERT(unit);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) {
        unit.State().m_movement->UpdateHeartbeatTimerA(time);
    }

    WOWGUID transportGuid = WOWGUID{ unit->GetTransportGUID() };

    if (transportGuid) {
        if (GameObject transport = GameObject::Find(transportGuid)) {
            MovementSetTransportUpdateTime(GameObjects::GetTransportUpdateTime(transport));
        }
    }

    CVehiclePassenger_C::OnSetActiveMover(unit);
}

void Units::SetLocalClientControl(Unit unit, bool control) {
    if (control) {
        unit.State().m_clientFlags |= (UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOCAL_CLIENT_CONTROLLED | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH);
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOCAL_CLIENT_CONTROLLED;

        if (unit.Fields().unitFieldCharmedby) {
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_CONTROLLED_BY_VIEWER;
        }

        unit.State().m_movement->ResetFallOnControlLoss();
    }

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::OnClientControlChanged((Units::IsLocalClientControlled(unit)) != 0);

        if (Units::IsLocalClientControlled(unit)) {
            Units::VehiclePassengerUpdateWorldCameraStateInstantly(unit);
        }
    }
}

void Units::ExecuteClientControlUpdate(Unit unit, WOWGUID guid, uint8_t state) {
    Units::SetLocalClientControl(unit, state != 0);
    CGCamera* camera = CGWorldFrame::GetActiveCamera();
    WOWGUID target = camera->m_targetGUID;

    if (target == guid) {
        if (Units::IsLocalClientControlled(unit)) {
            Units::SetActiveMover(guid.m_guid);
            return;
        }

        if (unit->m_obj->m_guid == Units::s_activeMover) {
            Units::SetActiveMover(0);
        }
    } else if (unit->m_obj->m_guid == Units::s_activeMover && !(Units::IsLocalClientControlled(unit))) {
        Unit other = Unit::From(ClntObjMgrObjectPtr(target, TYPE_OBJECT, __FILE__, __LINE__));

        if (other && (other->m_obj->m_type & TYPE_UNIT) && (Units::IsLocalClientControlled(other))) {
            Units::SetActiveMover(target.m_guid);
            return;
        }

        Units::SetActiveMover(0);
    }
}

void WriteMovementPacket(Unit unit, uint32_t msgId, CDataStore* msg, int32_t include) {
    if (!include || !unit || !Units::IsAllowedToSendMessage(unit, msgId)) {
        msg->Put(static_cast<uint8_t>(0));
        return;
    }

    msg->Put(static_cast<uint8_t>(1));
    Units::BuildMovementUpdate(unit, CMovement_C::GetCurrUpdateTime(), msgId, msg, 0.0f, 0);
}

void Units::SetDeferredClientControl(WOWGUID guid, uint8_t state) {
    if (!Units::s_deferredClientControlUpdateGUID || Units::s_deferredClientControlUpdateGUID == guid || !Units::s_deferredClientControlUpdateState || state) {
        Units::s_deferredClientControlUpdateGUID = guid;
        Units::s_deferredClientControlUpdateState = state;
    }
}

BOOL Packet_SMSG_CLIENT_CONTROL_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    uint8_t state;
    *msg >> guid;
    msg->Get(state);
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::ExecuteClientControlUpdate(unit, guid, state);
    } else {
        Units::SetDeferredClientControl(guid, state);
    }

    return TRUE;
}
