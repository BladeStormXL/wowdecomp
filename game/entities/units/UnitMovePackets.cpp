#include "game/entities/units/UnitMovePackets.h"
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/CMovementStatus.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/input/InputControl.h"
#include "game/world/camera/Camera.h"

// Packed movement messages: the largest size they may unpack to.
static const uint32_t MAX_UNPACKED_MESSAGES = 16 * 1024 * 1024;

// Counts the packets of packets being read, one inside the other, and refuses more than a few levels.
class MessageNesting {
    public:
    MessageNesting() {
        s_depth++;
    }

    ~MessageNesting() {
        s_depth--;
    }

    MessageNesting(const MessageNesting&) = delete;
    MessageNesting& operator=(const MessageNesting&) = delete;

    bool Allowed() const {
        return s_depth <= MAX_DEPTH;
    }

    private:
    static const uint32_t MAX_DEPTH = 4;
    static inline uint32_t s_depth = 0;
};

float Units::s_forcedRunSpeed;

BOOL Packet_SMSG_MULTIPLE_PACKETS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    // A packet of packets may hold another one, a few levels deep, not without end.
    MessageNesting nesting;

    if (!nesting.Allowed()) {
        msg->m_read = msg->m_size;
        return TRUE;
    }

    while (!msg->IsRead() && msg->m_read <= msg->m_size) {
        ClientServices::Connection()->ProcessMessage(time, msg, 1);
    }

    return TRUE;
}

int32_t Units::AckMessageHasValue(uint32_t msgId) {
    return msgId == CMSG_FORCE_RUN_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_SWIM_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_FLIGHT_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_WALK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_TURN_RATE_CHANGE_ACK
        || msgId == CMSG_FORCE_PITCH_RATE_CHANGE_ACK
        || msgId == CMSG_MOVE_HOVER_ACK
        || msgId == CMSG_MOVE_SET_CAN_FLY_ACK
        || msgId == CMSG_MOVE_FEATHER_FALL_ACK
        || msgId == CMSG_MOVE_WATER_WALK_ACK
        || msgId == CMSG_MOVE_SET_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY_ACK
        || msgId == CMSG_MOVE_SET_COLLISION_HGT_ACK;
}

BOOL Units::HandleMovementPacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnMoveEvent(unit, msgId, time, msg);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Units::HandleSpeedChangePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnSpeedChangeEvent(unit, msgId, time, msg);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Packet_MoveMode(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnMoveModePacket(unit, time, msgId, msg);
    }

    return TRUE;
}

BOOL Packet_SplineMoveEffect(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnSplineMoveEffectPacket(unit, msgId);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Packet_SplineSpeedChange(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    float value;
    msg->Get(value);
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnSplineSpeedChange(unit, msgId, value);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Packet_MSG_MOVE_TIME_SKIPPED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit) {
        msg->m_read = msg->m_size;
        return FALSE;
    }

    uint32_t skipped = 0;
    msg->Get(skipped);
    unit.State().m_movement->OnSkipTime(skipped);
    return TRUE;
}

int32_t Units::OnTurnStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t left) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        return 0;
    }

    return unit.State().m_movement->OnTurnStart(eventTime, update, left);
}

int32_t Units::OnPitchStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t up) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        return 0;
    }

    return unit.State().m_movement->OnPitchStart(eventTime, update, up);
}

int32_t Units::OnMoveUnRoot(Unit unit, uint32_t time, const CMovementStatus& status) {
    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;
    int32_t result = unit.State().m_movement->OnMoveUnRoot(time, status);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;
    return result;
}

int32_t Units::OnUnitMoveEvent(Unit unit, uint32_t time, const CMovementStatus& status) {
    if (unit.State().m_vehiclePassenger && (status.moveExtraFlags & MOVEFLAG2_WAIT_FOR_VEHICLE_TRANSITION_ANIM)) {
        Units::VehiclePassengerStartWaitingForVehicleTransitionAnim(unit, status.transportGuid.m_guid, status.transportSeat);
    }

    return unit.State().m_movement->OnTeleport(time, status);
}

int32_t Units::OnKnockBack(Unit unit, uint32_t time, const CMovementStatus& status, CDataStore* msg) {
    C2Vector direction = { 0.0f, 0.0f };
    float speed;
    float verticalSpeed;
    msg->Get(direction.x);
    msg->Get(direction.y);
    msg->Get(speed);
    msg->Get(verticalSpeed);
    return unit.State().m_movement->OnLaunch(time, status, direction, speed, verticalSpeed);
}

int32_t Units::OnMoveEvent(Unit unit, NETMESSAGE msgId, uint32_t eventTime, CDataStore* msg) {
    CMovementStatus update;
    *msg >> update;
    uint32_t now = OsGetAsyncTimeMs();
    int32_t changed;

    switch (msgId) {
        case MSG_MOVE_START_FORWARD:
            changed = unit.State().m_movement->OnMoveStart(now, update, 1);
            break;
        case MSG_MOVE_START_BACKWARD:
            changed = unit.State().m_movement->OnMoveStart(now, update, 0);
            break;
        case MSG_MOVE_STOP:
            changed = unit.State().m_movement->OnMoveStop(now, update);
            break;
        case MSG_MOVE_START_STRAFE_LEFT:
            changed = unit.State().m_movement->OnStrafeStart(now, update, 1);
            break;
        case MSG_MOVE_START_STRAFE_RIGHT:
            changed = unit.State().m_movement->OnStrafeStart(now, update, 0);
            break;
        case MSG_MOVE_STOP_STRAFE:
            changed = unit.State().m_movement->OnStrafeStop(now, update);
            break;
        case MSG_MOVE_JUMP:
            changed = unit.State().m_movement->OnJump(now, update);
            break;
        case MSG_MOVE_START_TURN_LEFT:
            changed = Units::OnTurnStart(unit, now, update, 1);
            break;
        case MSG_MOVE_START_TURN_RIGHT:
            changed = Units::OnTurnStart(unit, now, update, 0);
            break;
        case MSG_MOVE_STOP_TURN:
            changed = unit.State().m_movement->OnTurnStop(now, update);
            break;
        case MSG_MOVE_START_PITCH_UP:
            changed = Units::OnPitchStart(unit, now, update, 1);
            break;
        case MSG_MOVE_START_PITCH_DOWN:
            changed = Units::OnPitchStart(unit, now, update, 0);
            break;
        case MSG_MOVE_STOP_PITCH:
            changed = unit.State().m_movement->OnPitchStop(now, update);
            break;
        case MSG_MOVE_SET_RUN_MODE:
            changed = unit.State().m_movement->OnSetRunMode(now, update, 1);
            break;
        case MSG_MOVE_SET_WALK_MODE:
            changed = unit.State().m_movement->OnSetRunMode(now, update, 0);
            break;
        case MSG_MOVE_TELEPORT:
            changed = Units::OnUnitMoveEvent(unit, now, update);
            break;
        case MSG_MOVE_FALL_LAND:
        case MSG_MOVE_HEARTBEAT:
            changed = unit.State().m_movement->OnHeartBeat(now, update);
            break;
        case MSG_MOVE_START_SWIM:
        case MSG_MOVE_START_SWIM_CHEAT:
            changed = unit.State().m_movement->OnStartSwim(now, update);
            break;
        case MSG_MOVE_STOP_SWIM:
        case MSG_MOVE_STOP_SWIM_CHEAT:
            changed = unit.State().m_movement->OnStopSwim(now, update);
            break;
        case MSG_MOVE_TOGGLE_COLLISION_CHEAT:
            return 1;
        case MSG_MOVE_SET_FACING:
            changed = unit.State().m_movement->OnSetFacing(now, update);
            break;
        case MSG_MOVE_SET_PITCH:
            changed = unit.State().m_movement->OnSetPitch(now, update);
            break;
        case MSG_MOVE_ROOT:
            changed = unit.State().m_movement->OnMoveRoot(now, update);
            break;
        case MSG_MOVE_UNROOT:
            changed = Units::OnMoveUnRoot(unit, now, update);
            break;
        case MSG_MOVE_KNOCK_BACK:
            changed = Units::OnKnockBack(unit, now, update, msg);
            break;
        case MSG_MOVE_HOVER:
            changed = unit.State().m_movement->OnMoveHover(now, update);
            break;
        case MSG_MOVE_FEATHER_FALL:
            changed = unit.State().m_movement->OnSetFeatherFall(now, update);
            break;
        case MSG_MOVE_WATER_WALK:
            changed = unit.State().m_movement->OnSetWaterWalk(now, update);
            break;
        case MSG_MOVE_UPDATE_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY:
            changed = unit.State().m_movement->OnUpdateCanTransitionBetweenSwimAndFly(now, update);
            break;
        case MSG_MOVE_START_ASCEND:
            changed = unit.State().m_movement->OnStartAscendDescend(now, update, 1);
            break;
        case MSG_MOVE_STOP_ASCEND:
            changed = unit.State().m_movement->OnStopAscend(now, update);
            break;
        case MSG_MOVE_START_DESCEND:
            changed = unit.State().m_movement->OnStartAscendDescend(now, update, 0);
            break;
        case MSG_MOVE_UPDATE_CAN_FLY:
            changed = unit.State().m_movement->OnUpdateCanFly(now, update);
            break;
        case MSG_MOVE_GRAVITY_CHNG:
            changed = unit.State().m_movement->OnGravityChange(now, update);
            break;
        default:
            return 0;
    }

    if (changed) {
        Units::MoveEventHappened(unit, msgId);
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    return 1;
}

int32_t Units::OnSpeedChangeEvent(Unit unit, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CMovementStatus status;
    *msg >> status;
    uint32_t now = OsGetAsyncTimeMs();
    float value;
    msg->Get(value);

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        switch (msgId) {
            case MSG_MOVE_SET_RUN_SPEED:
                unit.State().m_movement->OnRunSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_RUN_BACK_SPEED:
                unit.State().m_movement->OnRunBackSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_WALK_SPEED:
                unit.State().m_movement->OnWalkSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_SWIM_SPEED:
                unit.State().m_movement->OnSwimSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_SWIM_BACK_SPEED:
                unit.State().m_movement->OnSwimBackSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_TURN_RATE:
                unit.State().m_movement->OnTurnRateChange(now, value);
                return 1;
            case MSG_MOVE_SET_FLIGHT_SPEED:
                unit.State().m_movement->OnFlightSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_FLIGHT_BACK_SPEED:
                unit.State().m_movement->OnFlightBackSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_PITCH_RATE:
                unit.State().m_movement->OnPitchRateChange(now, value);
                return 1;
            case MSG_MOVE_SET_COLLISION_HGT:
                unit.State().m_movement->OnSetCollisionHeight(now, value);
                return 1;
            default:
                return 0;
        }
    }

    int32_t changed;

    switch (msgId) {
        case MSG_MOVE_SET_RUN_SPEED:
            changed = unit.State().m_movement->OnRunSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_RUN_BACK_SPEED:
            changed = unit.State().m_movement->OnRunBackSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_WALK_SPEED:
            changed = unit.State().m_movement->OnWalkSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_SWIM_SPEED:
            changed = unit.State().m_movement->OnSwimSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_SWIM_BACK_SPEED:
            changed = unit.State().m_movement->OnSwimBackSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_TURN_RATE:
            changed = unit.State().m_movement->OnTurnRateChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_FLIGHT_SPEED:
            changed = unit.State().m_movement->OnFlightSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_FLIGHT_BACK_SPEED:
            changed = unit.State().m_movement->OnFlightBackSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_PITCH_RATE:
            changed = unit.State().m_movement->OnPitchRateChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_COLLISION_HGT:
            changed = unit.State().m_movement->OnSetCollisionHeightOther(now, status, value);
            break;
        default:
            return 0;
    }

    if (changed) {
        Units::MoveEventHappened(unit, msgId);
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    return 1;
}

int32_t Units::OnMoveModePacket(Unit unit, uint32_t time, NETMESSAGE msgId, CDataStore* msg) {
    uint32_t now = OsGetAsyncTimeMs();
    uint32_t ackCounter = 0;
    msg->Get(ackCounter);
    float value;

    switch (msgId) {
        case MSG_MOVE_TELEPORT_ACK:
            Units::OnTeleportAck(unit, now, ackCounter, msg);
            return 1;
        case SMSG_MOVE_SET_WATER_WALK:
            unit.State().m_movement->OnWaterWalkLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_SET_LAND_WALK:
            unit.State().m_movement->OnWaterWalkLocal(now, ackCounter, 0);
            return 1;
        case SMSG_FORCE_RUN_SPEED_CHANGE: {
            uint8_t forced;
            msg->Get(forced);
            msg->Get(value);

            if (forced) {
                Units::s_forcedRunSpeed = value;
            }

            unit.State().m_movement->OnRunSpeedChangeLocal(now, ackCounter, value);
            return 1;
        }
        case SMSG_FORCE_RUN_BACK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnRunBackSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_SWIM_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnSwimSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_MOVE_ROOT:
            unit.State().m_movement->OnRootLocal(now, ackCounter, 1);
            return 1;
        case SMSG_FORCE_MOVE_UNROOT:
            unit.State().m_movement->OnRootLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_KNOCK_BACK:
            Units::OnKnockBackLocal(unit, now, ackCounter, msg);
            return 1;
        case SMSG_MOVE_SET_FEATHER_FALL:
            unit.State().m_movement->OnFeatherFallLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_SET_NORMAL_FALL:
            unit.State().m_movement->OnFeatherFallLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_SET_HOVERING:
            unit.State().m_movement->OnHoverLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_UNSET_HOVERING:
            unit.State().m_movement->OnHoverLocal(now, ackCounter, 0);
            return 1;
        case SMSG_FORCE_WALK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnWalkSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_SWIM_BACK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnSwimBackSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_TURN_RATE_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnTurnRateChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_MOVE_ENABLE_TRANSITION_BETWEEN_SWIM_AND_FLY:
            unit.State().m_movement->OnCanTransitionBetweenSwimAndFlyLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_DISABLE_TRANSITION_BETWEEN_SWIM_AND_FLY:
            unit.State().m_movement->OnCanTransitionBetweenSwimAndFlyLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_SET_CAN_FLY:
            unit.State().m_movement->OnCanFlyLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_UNSET_CAN_FLY:
            unit.State().m_movement->OnCanFlyLocal(now, ackCounter, 0);
            return 1;
        case SMSG_FORCE_FLIGHT_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnFlightSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnFlightBackSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_PITCH_RATE_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnPitchRateChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_MOVE_DISABLE_GRAVITY:
            unit.State().m_movement->OnDisableGravityLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_ENABLE_GRAVITY:
            unit.State().m_movement->OnDisableGravityLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_SET_COLLISION_HGT:
            msg->Get(value);
            unit.State().m_movement->OnSetCollisionHeightLocal(now, ackCounter, value);
            return 1;
        default:
            return 1;
    }
}

int32_t Units::OnSplineMoveEffectPacket(Unit unit, NETMESSAGE msgId) {
    CMovement_C* movement = unit.State().m_movement;
    movement->FlushMoveQueue(0, 0);

    switch (msgId) {
        case SMSG_MOVE_SPLINE_ROOT:
            movement->OnSplineRoot();
            break;
        case SMSG_MOVE_SPLINE_UNROOT:
            movement->OnSplineUnRoot();
            break;
        case SMSG_MOVE_SPLINE_SET_FEATHER_FALL:
            movement->OnFeatherFall(1);
            break;
        case SMSG_MOVE_SPLINE_SET_NORMAL_FALL:
            movement->OnFeatherFall(0);
            break;
        case SMSG_MOVE_SPLINE_SET_HOVER:
            movement->OnSplineToggleHover(1);
            break;
        case SMSG_MOVE_SPLINE_UNSET_HOVER:
            movement->OnSplineToggleHover(0);
            break;
        case SMSG_MOVE_SPLINE_SET_WATER_WALK:
            movement->OnWaterWalk(1);
            break;
        case SMSG_MOVE_SPLINE_SET_LAND_WALK:
            movement->OnWaterWalk(0);
            break;
        case SMSG_MOVE_SPLINE_START_SWIM:
            movement->OnSplineStartSwim();
            break;
        case SMSG_MOVE_SPLINE_STOP_SWIM:
            movement->OnSplineStopSwim();
            break;
        case SMSG_MOVE_SPLINE_SET_RUN_MODE:
            movement->OnSetRunMode(1);
            break;
        case SMSG_MOVE_SPLINE_SET_WALK_MODE:
            movement->OnSetRunMode(0);
            break;
        case SMSG_MOVE_SPLINE_SET_FLYING:
            movement->SplineToggleEnableFlying(1);
            break;
        case SMSG_MOVE_SPLINE_UNSET_FLYING:
            movement->SplineToggleEnableFlying(0);
            break;
        case SMSG_MOVE_SPLINE_DISABLE_GRAVITY:
            movement->OnSplineEnableGravity(0);
            break;
        case SMSG_MOVE_SPLINE_ENABLE_GRAVITY:
            movement->OnSplineEnableGravity(1);
            break;
        default:
            return 0;
    }

    Units::MoveEventHappened(unit, msgId);
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    return 1;
}

int32_t Units::OnSplineSpeedChange(Unit unit, NETMESSAGE msgId, float value) {
    switch (msgId) {
        case SMSG_MOVE_SPLINE_SET_RUN_SPEED:
            unit.State().m_movement->OnRunSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_RUN_BACK_SPEED:
            unit.State().m_movement->OnRunBackSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_SWIM_SPEED:
            unit.State().m_movement->OnSwimSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_WALK_BACK_SPEED:
            unit.State().m_movement->OnWalkSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_SWIM_BACK_SPEED:
            unit.State().m_movement->OnSwimBackSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_TURN_RATE:
            unit.State().m_movement->OnTurnRateChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_FLIGHT_SPEED:
            unit.State().m_movement->OnFlightSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_FLIGHT_BACK_SPEED:
            unit.State().m_movement->OnFlightBackSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_PITCH_RATE:
            unit.State().m_movement->OnPitchRateChange(value);
            break;
        default:
            return 0;
    }

    Units::MoveEventHappened(unit, msgId);
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    return 1;
}

C3Vector* ReadPackedVector3(CDataStore* msg, const C3Vector& base, C3Vector* out) {
    uint32_t packed;
    msg->Get(packed);
    int32_t z = static_cast<int32_t>(packed) >> 22;
    float y = static_cast<float>(static_cast<int32_t>((packed >> 11) << 21) >> 21) * 0.25f;
    out->x = base.x - static_cast<float>(static_cast<int32_t>(packed << 21) >> 21) * 0.25f;
    out->y = base.y - y;
    out->z = base.z - 0.25f * static_cast<float>(z);
    return out;
}

C3Vector* ComputeTransportRelativeMovement(const C3Vector& position, C3Vector* points, uint32_t& count, WOWGUID transport) {
    C3Vector pos = position;

    if (transport.m_guid) {
        C44Matrix matrix;
        MovementGetTransportMtxX(transport, &matrix, WOWGUID{ 0 }, __FILE__, __LINE__);
        pos *= matrix.AffineInverse();
    }

    if (count == 1) {
        if ((points[0].x - pos.x) * (points[0].x - pos.x) + (points[0].y - pos.y) * (points[0].y - pos.y) + (points[0].z - pos.z) * (points[0].z - pos.z) >= 0.00077160494f) {
            points[-1] = pos;
            count++;
            return points - 1;
        }

        count = 0;
        return nullptr;
    }

    int32_t segments = count - 1;
    int32_t i = 0;
    int32_t behind = 0;
    int32_t ahead = 0;

    for (; i < segments; i++) {
        C3Vector dir = points[i + 1] - points[i];
        float d = -(dir.z * pos.z + dir.y * pos.y + dir.x * pos.x);
        float start = dir.z * points[i].z + dir.y * points[i].y + dir.x * points[i].x + d;
        float end = dir.z * points[i + 1].z + dir.y * points[i + 1].y + dir.x * points[i + 1].x + d;

        if (start >= 0.0f && end >= 0.0f) {
            ahead++;
        } else if (start <= 0.0f && end <= 0.0f) {
            behind++;
        } else {
            break;
        }
    }

    if (ahead == segments) {
        if ((points[0].x - pos.x) * (points[0].x - pos.x) + (points[0].y - pos.y) * (points[0].y - pos.y) >= 1.0f) {
            points[-1] = pos;
            count++;
            return points - 1;
        }

        return points;
    }

    if (behind == segments) {
        C3Vector& last = points[count - 1];

        if ((last.x - pos.x) * (last.x - pos.x) + (last.z - pos.z) * (last.z - pos.z) + (last.y - pos.y) * (last.y - pos.y) >= 0.00077160494f) {
            points[0] = pos;
            points[1] = points[count - 1];
            count = 2;
            return points;
        }

        count = 0;
        return nullptr;
    }

    if (segments <= 0) {
        return points;
    }

    for (i = 0; i < static_cast<int32_t>(count - 1); i++) {
        C3Vector dir = points[i + 1] - points[i];
        float scale = 1.0f / CMath::sqrt_(dir.z * dir.z + dir.y * dir.y + dir.x * dir.x);
        dir.x *= scale;
        dir.y *= scale;
        dir.z *= scale;
        float d = -(pos.z * dir.z + dir.y * pos.y + dir.x * pos.x);
        float start = dir.z * points[i].z + dir.y * points[i].y + dir.x * points[i].x + d;
        float end = dir.x * points[i + 1].x + (dir.y * points[i + 1].y + dir.z * points[i + 1].z) + d;

        if (start > 0.0f || end < 0.0f) {
            if (start >= 0.0f && end >= 0.0f) {
                count -= i;
                C3Vector* result = &points[i];

                if ((result->y - pos.y) * (result->y - pos.y) + (result->x - pos.x) * (result->x - pos.x) < 1.0f) {
                    return result;
                }

                result[-1] = pos;
                count++;
                return result - 1;
            }

            continue;
        }

        float t = start / (start - end);
        C3Vector projected = { (points[i + 1].x - points[i].x) * t + points[i].x, (points[i + 1].y - points[i].y) * t + points[i].y, (points[i + 1].z - points[i].z) * t + points[i].z };

        if ((points[i + 1].y - projected.y) * (points[i + 1].y - projected.y) + (points[i + 1].z - projected.z) * (points[i + 1].z - projected.z) + (points[i + 1].x - projected.x) * (points[i + 1].x - projected.x) >= 0.00077160494f) {
            points[i] = projected;
        } else if ((points[i + 1].x - pos.x) * (points[i + 1].x - pos.x) + (points[i + 1].y - pos.y) * (points[i + 1].y - pos.y) + (points[i + 1].z - pos.z) * (points[i + 1].z - pos.z) >= 0.00077160494f) {
            points[i] = pos;
            count -= i;
            return &points[i];
        } else if (++i == segments) {
            count = 0;
            return nullptr;
        }

        count -= i;
        return &points[i];
    }

    return points;
}

void Units::FaceTarget(Unit unit, const WOWGUID& target, int32_t flush) {
    CGObject_C* object = ClntObjMgrObjectPtr(target, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        C3Vector targetPosition = object->GetPosition();
        C3Vector position = unit->GetPosition();
        unit.State().m_movement->SetFacingAndFlush(CalculateFacingTo(&position, &targetPosition), flush);
    }
}

BOOL Units::HandleMonsterMovePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit) {
        msg->m_read = msg->m_size;
        return FALSE;
    }

    SmartGUID transport;
    uint8_t seat;

    if (msgId == SMSG_MONSTER_MOVE_TRANSPORT) {
        *msg >> transport;
        msg->Get(seat);
    } else {
        transport.m_guid = 0;
        seat = 0xFF;
    }

    uint8_t exitVoluntary = 0;
    msg->Get(exitVoluntary);
    Units::SetVehicleExitVoluntary(unit, exitVoluntary);

    if (!Units::DeferVehicleTransitionSpline(unit, msg, transport.m_guid, seat)) {
        Units::OnMonsterMove(unit, msg, msgId, transport.m_guid, seat, 1);
    }

    return TRUE;
}

// Monster move facing/stop selector read after the start position.
enum MONSTER_MOVE_TYPE : uint8_t {
    MONSTER_MOVE_NORMAL = 0,
    MONSTER_MOVE_STOP = 1, // No path; snaps when already within s_cvPathingDistTolerance.
    MONSTER_MOVE_FACE_POINT = 2,
    MONSTER_MOVE_FACE_TARGET = 3,
    MONSTER_MOVE_FACE_ANGLE = 4,
};

// Assertion builds: 12213 checks every float OnMonsterMove reads or builds with CMath::checkfloats against
// +-9.9999996e24, named "OnMonsterMove_<value>".
// Only a build with assertions has them.
#if defined(WOWDECOMP_ASSERTIONS)
#define MONSTER_MOVE_CHECK_FLOATS(values, count, name) CMath::checkfloats(reinterpret_cast<const float*>(values), count, name, -9.9999996e24f, 9.9999996e24f)
#else
#define MONSTER_MOVE_CHECK_FLOATS(values, count, name) ((void)0)
#endif

void Units::OnMonsterMove(Unit unit, CDataStore* msg, NETMESSAGE msgId, uint64_t transport, uint8_t seat, int32_t flush) {
    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;

    if (flush) {
        unit.State().m_movement->FlushMoveQueue(0, 0);
    }

    unit.State().m_movement->ForceSetTransport(WOWGUID{ transport }, seat, 1);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;

    if (unit.State().m_movement->GetTransportGUID().m_guid != transport) {
        STORM_ASSERT(!Units::IsActiveMover(unit));
        return;
    }

    unit.State().m_movement->SetAnimTierInTrans(0);
    C3Vector start = { 0.0f, 0.0f, 0.0f };
    msg->Get(start.x);
    msg->Get(start.y);
    msg->Get(start.z);
    MONSTER_MOVE_CHECK_FLOATS(&start, 3, "OnMonsterMove_serverLoc");
    uint32_t splineId;
    msg->Get(splineId);
    uint8_t faceType;
    msg->Get(faceType);
    C3Vector facePoint = { 0.0f, 0.0f, 0.0f };
    WOWGUID faceTarget = WOWGUID{ 0 };
    float faceAngle = 0.0f;

    switch (faceType) {
        case MONSTER_MOVE_STOP: {
            C3Vector position = unit->GetRawPosition();
            MONSTER_MOVE_CHECK_FLOATS(&position, 3, "OnMonsterMove_rawpos");
            float squaredDist = (start.x - position.x) * (start.x - position.x) + (start.y - position.y) * (start.y - position.y) + (start.z - position.z) * (start.z - position.z);
            MONSTER_MOVE_CHECK_FLOATS(&squaredDist, 1, "OnMonsterMove_squaredDist");

            if (Units::s_cvPathingDistTolerance->m_floatValue * Units::s_cvPathingDistTolerance->m_floatValue > squaredDist) {
                unit.State().m_movement->OnSplineSnap(splineId, start, 0, 1);
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                return;
            }

            break;
        }
        case MONSTER_MOVE_FACE_POINT:
            *msg >> facePoint;
            MONSTER_MOVE_CHECK_FLOATS(&facePoint, 3, "OnMonsterMove_final_facingSpot");
            break;
        case MONSTER_MOVE_FACE_TARGET:
            msg->Get(faceTarget.m_guid);
            break;
        case MONSTER_MOVE_FACE_ANGLE:
            msg->Get(faceAngle);
            MONSTER_MOVE_CHECK_FLOATS(&faceAngle, 1, "OnMonsterMove_final_facingAngle");
            break;
    }

    float verticalAcceleration = 0.0f;
    uint32_t parabolicStart = 0;
    uint32_t animStart = 0;
    uint8_t animType = 0;
    uint32_t duration;
    uint32_t splineFlags;
    uint32_t numPoints;

    if (faceType == MONSTER_MOVE_STOP) {
        duration = 0;
        splineFlags = SPLINEFLAG_CAN_SWIM;
        numPoints = 1;
    } else {
        msg->Get(splineFlags);

        if (splineFlags & SPLINEFLAG_ANIMATION) {
            msg->Get(animType);
            msg->Get(animStart);
        }

        msg->Get(duration);

        if (splineFlags & SPLINEFLAG_PARABOLIC) {
            msg->Get(verticalAcceleration);
            msg->Get(parabolicStart);
        }

        msg->Get(numPoints);
    }

    STORM_ASSERT(numPoints > 0);

    // Every point but the first takes at least four bytes of the packet.
    if (!numPoints || numPoints > msg->clampCount(numPoints, 4) + 1) {
        return;
    }

    std::vector<C3Vector> pointStorage(numPoints + 4);
    C3Vector* points = pointStorage.data();
    C3Vector direction = { 0.0f, 0.0f, 0.0f };
    C3Vector end = { 0.0f, 0.0f, 0.0f };
    float facing = unit->GetRawFacing();
    direction.x = cosf(facing);
    direction.y = sinf(facing);
    uint32_t pointCount;

    if (faceType == MONSTER_MOVE_STOP) {
        C3Vector position = unit->GetRawPosition();
        points[0] = position - direction;
        MONSTER_MOVE_CHECK_FLOATS(&position, 3, "OnMonsterMove_position1");
        MONSTER_MOVE_CHECK_FLOATS(&points[0], 3, "OnMonsterMove_behind1");
        points[1] = position;
        points[2] = start;
        points[3] = start;
        end = start;
        pointCount = 4;
    } else if (!(splineFlags & (SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM))) {
        *msg >> end;
        MONSTER_MOVE_CHECK_FLOATS(&end, 3, "OnMonsterMove_endPoint1");
        C3Vector* path = &points[2];
        path[0] = start;
        uint32_t count = 1;

        if (numPoints <= 1) {
            if ((end.x - start.x) * (end.x - start.x) + (end.y - start.y) * (end.y - start.y) + (end.z - start.z) * (end.z - start.z) > 0.00077160494f) {
                path[1] = end;
                count = 2;
            }
        } else {
            C3Vector middle = { (start.x + end.x) * 0.5f, (end.y + start.y) * 0.5f, 0.5f * (end.z + start.z) };

            for (uint32_t i = 0; i < numPoints - 1; i++) {
                C3Vector offset;
                ReadPackedVector3(msg, middle, &offset);
                path[count] = offset;
                MONSTER_MOVE_CHECK_FLOATS(&path[count], 3, "OnMonsterMove_pathPoints_compressed");
                count++;
            }

            path[count] = end;
            count++;
        }

        C3Vector position = unit->GetPosition();
        C3Vector* trimmed = ComputeTransportRelativeMovement(position, path, count, WOWGUID{ transport });
        C3Vector* spline = trimmed - 1;

        if (!spline || !count) {
            pointCount = 0;
        } else {
            spline[count + 1] = spline[count];
            MONSTER_MOVE_CHECK_FLOATS(&spline[count + 1], 3, "OnMonsterMove_pathPoints_n");
            pointCount = count + 2;
            points = spline;
#if defined(WOWDECOMP_ASSERTIONS)
            C3Vector behindDir = spline[2] - spline[1];
            MONSTER_MOVE_CHECK_FLOATS(&behindDir, 3, "OnMonsterMove_behindDir");
#endif
            spline[0] = spline[1] - (spline[2] - spline[1]);
            MONSTER_MOVE_CHECK_FLOATS(&spline[0], 3, "OnMonsterMove_pathPoints0");
        }
    } else {
        C3Vector position = unit->GetRawPosition();
        points[0] = position - direction;
        MONSTER_MOVE_CHECK_FLOATS(&position, 3, "OnMonsterMove_position2");
        MONSTER_MOVE_CHECK_FLOATS(&points[0], 3, "OnMonsterMove_behind2");
        points[1] = position;
        uint32_t count = 2;
        C3Vector point = { 0.0f, 0.0f, 0.0f };
        msg->Get(point.x);
        msg->Get(point.y);
        msg->Get(point.z);
        MONSTER_MOVE_CHECK_FLOATS(&point, 3, "OnMonsterMove_point1");

        if ((point.x - position.x) * (point.x - position.x) + (point.y - position.y) * (point.y - position.y) + (point.z - position.z) * (point.z - position.z) >= 0.00077160494f) {
            points[2] = point;
            count = 3;
        }

        for (uint32_t i = 1; i < numPoints; i++) {
            msg->Get(point.x);
            msg->Get(point.y);
            msg->Get(point.z);
            MONSTER_MOVE_CHECK_FLOATS(&point, 3, "OnMonsterMove_point2");
            points[count] = point;
            count++;
        }

        if (splineFlags & SPLINEFLAG_CYCLIC) {
            points[count] = points[2];
            count++;
            points[count] = points[3];
            end = points[2];
        } else {
            points[count] = point;
            end = point;
        }

        pointCount = count + 1;
    }

    // A message that ended before its points gave zeros for them: that is no path to follow.
    if (msg->failed()) {
        return;
    }

    bool started = false;

    if (pointCount > 3) {
        float length = 0.0f;

        for (uint32_t i = pointCount - 3; i > 0; i--) {
            MONSTER_MOVE_CHECK_FLOATS(&points[i + 1], 3, "msgPoints[i]");
            MONSTER_MOVE_CHECK_FLOATS(&points[i], 3, "msgPoints[i-1]");
            length += CMath::sqrt_((points[i + 1].x - points[i].x) * (points[i + 1].x - points[i].x) + (points[i + 1].y - points[i].y) * (points[i + 1].y - points[i].y) + (points[i + 1].z - points[i].z) * (points[i + 1].z - points[i].z));
        }

        if (length > 0.16666667f) {
            float speed = unit.State().m_movement->m_runSpeed * 4.0f;

            if (speed <= 28.0f) {
                speed = 28.0f;
            }

            if (splineFlags & (SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM)) {
                speed = 50.0f;
            }

            if (duration) {
                float required = length / (static_cast<float>(duration) * 0.001f);

                if (required < speed) {
                    speed = required;
                }
            }

            if (speed > 0.00000095367432f) {
                float time = length / speed * 1000.0f;
                duration = CMath::fint_(time) > 1 ? CMath::fint_(time) : 1;

                if (unit.State().m_movement->OnSpline(points, pointCount, duration, splineFlags, splineId)) {
                    switch (faceType) {
                        case MONSTER_MOVE_FACE_POINT:
                            unit.State().m_movement->SetSplineFacePoint(facePoint);
                            break;
                        case MONSTER_MOVE_FACE_TARGET:
                            unit.State().m_movement->SetSplineFaceTarget(faceTarget);
                            break;
                        case MONSTER_MOVE_FACE_ANGLE:
                            unit.State().m_movement->SetSplineFaceAngle(faceAngle);
                            break;
                    }

                    if (splineFlags & SPLINEFLAG_PARABOLIC) {
                        unit.State().m_movement->SetSplineParabolic(verticalAcceleration, parabolicStart);
                    } else if (splineFlags & SPLINEFLAG_ANIMATION) {
                        if ((unit.State().m_animation.m_animTier == ANIM_TIER_FLY && (animType == 0 || animType == 2)) || (unit.State().m_animation.m_animTier == ANIM_TIER_HOVER && animType == 0)) {
                            M2SequenceInfo info;
                            info.Clear();
                            unit->GetObjectModel()->GetSequenceInfo(ANIM_FLY_TO_GROUND, 0, info);

                            if (duration > info.m_duration + animStart) {
                                animStart = duration - info.m_duration;
                            }
                        }

                        unit.State().m_movement->SetSplineAnimation(animType, animStart);
                    }

                    if (unit->m_obj->m_guid == Units::s_activeMover) {
                        CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
                    }

                    started = true;
                }
            }
        }
    }

    if (!started) {
        switch (faceType) {
            case MONSTER_MOVE_FACE_POINT: {
                C3Vector target = unit.State().m_movement->CPassenger::GetPosition(facePoint);
                C3Vector position = unit->GetPosition();
                unit.State().m_movement->SetFacingAndFlush(CalculateFacingTo(&position, &target), flush);
                break;
            }
            case MONSTER_MOVE_FACE_TARGET:
                Units::FaceTarget(unit, faceTarget, flush);
                break;
            case MONSTER_MOVE_FACE_ANGLE:
                unit.State().m_movement->SetFacingAndFlush(unit.State().m_movement->GetFacing(faceAngle), flush);
                break;
        }

        unit.State().m_movement->OnSplineSnap(splineId, end, splineFlags, flush);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateWorldMatrix();
    }

    Units::ChangeStandState(unit, UNIT_STANDING);

    Units::CancelRangedMode(unit);

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

void Units::OnKnockBackLocal(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg) {
    Units::OnMovementInitiated(unit, true, false);
    C2Vector direction = { 0.0f, 0.0f };
    float speed;
    float verticalSpeed;
    msg->Get(direction.x);
    msg->Get(direction.y);
    msg->Get(speed);
    msg->Get(verticalSpeed);

    if (unit->m_obj->m_guid != Units::s_activeMover) {
        Units::SetActiveMover(unit->m_obj->m_guid.m_guid);
    }

    unit.State().m_movement->OnLaunchLocal(time, ackCounter, direction, speed, verticalSpeed);
}

void Units::OnTeleportAck(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg) {
    CMovementStatus status;
    *msg >> status;

    if (ClntObjMgrGetPlayerType()) {
        CDataStore response;
        response.Put(static_cast<uint32_t>(MSG_MOVE_TELEPORT_ACK));
        response.Put(unit->m_obj->m_guid.m_guid);
        response.Put(ackCounter);
        response.Put(time);
        response.Finalize();
        ClientServices::Send2(&response);
        return;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->CameraTeleported(status.facing);
    }

    if (unit->m_obj->m_guid != Units::s_activeMover) {
        Units::SetActiveMover(unit->m_obj->m_guid.m_guid);
    }

    Units::OnMovementInitiated(unit, true, false);
    unit.State().m_movement->OnTeleportLocal(time, ackCounter, status);
}

void Units::SetUpdateInfo(Unit unit, const CClientMoveUpdate& update, int32_t activeMover) {
    unit.State().m_movement->SetUpdateInfo(OsGetAsyncTimeMs(), update, activeMover);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING_FAR) {
        Units::OnCollideFalling(unit);
    }
}

BOOL Packet_SMSG_FLIGHT_SPLINE_SYNC(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_FLIGHT_SPLINE_SYNC);

    float progress;
    SmartGUID guid;
    msg->Get(progress);
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_movement->ComputeSplineDurationModifier(progress);
    }

    return TRUE;
}

static int32_t UnpackAndProcessOpcodes(CDataStore* msg, uint32_t time, int32_t compressed) {
    MessageNesting nesting;

    if (!nesting.Allowed()) {
        msg->m_read = msg->m_size;
        return 1;
    }

    uint32_t origSize = msg->read<uint32_t>();
    std::vector<uint8_t> unpacked;
    std::span<const uint8_t> data;

    if (compressed) {
        std::optional<std::vector<uint8_t>> whole = SCompUnpackAnnounced(msg->bytes(msg->remaining()), origSize, MAX_UNPACKED_MESSAGES);

        if (!whole) {
            return 1;
        }

        unpacked = std::move(*whole);
        data = unpacked;
    } else {
        data = msg->bytes(msg->remaining());
    }

    // The store only reads these bytes.
    CDataStore stream(const_cast<uint8_t*>(data.data()), static_cast<uint32_t>(data.size()));

    // A message that claims more bytes than are left ends the list.
    while (!stream.failed() && stream.remaining()) {
        uint8_t length = stream.read<uint8_t>();
        std::span<const uint8_t> message = stream.bytes(length);

        if (stream.failed()) {
            break;
        }

        CDataStore packet(const_cast<uint8_t*>(message.data()), static_cast<uint32_t>(message.size()));
        ClientServices::Connection()->ProcessMessage(time, &packet, 0);
    }

    return 1;
}

BOOL Packet_SMSG_COMPRESSED_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return UnpackAndProcessOpcodes(msg, time, 1);
}

BOOL Packet_SMSG_MULTIPLE_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return UnpackAndProcessOpcodes(msg, time, 0);
}
