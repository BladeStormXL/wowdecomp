#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;

BOOL Packet_SMSG_CLIENT_CONTROL_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void WriteMovementPacket(Unit unit, uint32_t msgId, CDataStore* msg, int32_t include);

/** The moves of a unit this client drives: what the keys do, what is sent of it, and who drives whom. */
namespace Units {
    void InitActiveMover(const WOWGUID& guid);
    int32_t ClampRawAngleToLegalFacingRange(Unit unit, float& angle);
    void SetLocalClientControl(Unit unit, bool control);
    extern WOWGUID s_activeMover;
    extern WOWGUID s_deferredClientControlUpdateGUID;
    extern uint8_t s_deferredClientControlUpdateState;
    void SetDeferredClientControl(WOWGUID guid, uint8_t state);
    BOOL IsActiveMover(Unit unit);
    void UpdateFloodsafeMoveEvents(Unit unit, uint32_t time);
    bool IsLocalClientControlled(Unit unit);
    void RotateFacing(Unit unit, float delta);
    bool IsClientControlled(Unit unit);
    void OnCollideFallReset(Unit unit, uint32_t time);
    int32_t OnCollideFallLandNotify(Unit unit, uint32_t time, uint32_t oldFlags, uint32_t oldFlags2, int32_t jumping);
    void SendSplineDone(Unit unit, uint32_t time, uint32_t splineId);
    bool CanTurnWhileCasting(Unit unit);
    void OnFlightLocal(Unit unit, uint32_t eventTime, int32_t flying);
    void OnMoveStartLocal(Unit unit, uint32_t eventTime, int32_t forward);
    void OnMoveStopLocal(Unit unit, uint32_t eventTime);
    void OnStrafeStartLocal(Unit unit, uint32_t eventTime, int32_t left);
    void OnStrafeStopLocal(Unit unit, uint32_t eventTime);
    void OnTurnStartLocal(Unit unit, uint32_t eventTime, int32_t left);
    void OnTurnStopLocal(Unit unit, uint32_t eventTime);
    void OnPitchStartLocal(Unit unit, uint32_t eventTime, int32_t up);
    void OnPitchStopLocal(Unit unit, uint32_t eventTime);
    void OnAscendDescendStartLocal(Unit unit, uint32_t eventTime, int32_t ascend);
    void OnAscendDescendStopLocal(Unit unit, uint32_t eventTime);
    void OnFallLocal(Unit unit, uint32_t eventTime);
    void ChangeStandState(Unit unit, UNITSTANDSTATE standState);
    void TryJumpOrAscend(Unit unit, uint32_t eventTime);
    int32_t ProcessLocalMoveEvent(Unit unit, uint32_t eventTime, uint32_t msgId, bool send, float value, uint32_t index, uint64_t transport, uint8_t seat);
    int32_t SendMovementUpdate(Unit unit, uint32_t time, uint32_t messageId, float value, uint32_t index, uint64_t transport, uint8_t seat);
    int32_t BuildMovementUpdate(Unit unit, uint32_t time, uint32_t msgId, CDataStore* msg, float value, uint32_t index);
    BOOL IsAllowedToSendMessage(Unit unit, uint32_t msgId);
    void SendTimeSkip(Unit unit, uint32_t skip);
    int32_t HandleFloodsafeTurnEvent(Unit unit, uint32_t time, uint32_t msgId);
    int32_t HandleFloodsafePitchEvent(Unit unit, uint32_t time, uint32_t msgId);
    int32_t FlushFloodsafeMoveEvents(Unit unit, uint32_t time);
    BOOL IsBelowHalfBaseSpeed(Unit unit);
    void CancelRangedMode(Unit unit);
    void MoveEventHappened(Unit unit, uint32_t msgId);
    void ToggleRunModeLocal(Unit unit, uint32_t eventTime);
    void RequestRepopOnLanding(Unit unit);
    BOOL IsFacingUnchangedSinceSent(Unit unit);
    void OnCollideFalling(Unit unit);
    void OnCollideFallLand(Unit unit, uint32_t oldFlags, int32_t jumping);
    void ExecuteClientControlUpdate(Unit unit, WOWGUID guid, uint8_t state);
    void OnSetPitchLocal(Unit unit, uint32_t eventTime, float pitch);
    void OnPitchToAngleLocal(Unit unit, uint32_t eventTime, float pitch);
    void OnTurnToAngleLocal(Unit unit, uint32_t eventTime, float facing);
    void OnSetRawFacingLocal(Unit unit, uint32_t eventTime, float facing);
    void OnMovementInitiated(Unit unit, bool clearTracking, bool keepLoot);
    int32_t SendMovementUpdate(Unit unit, uint32_t messageId);
    void SetActiveMover(uint64_t guid);
}
