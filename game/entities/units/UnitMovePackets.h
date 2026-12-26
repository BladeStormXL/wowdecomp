#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;
struct CClientMoveUpdate;
struct CMovementStatus;

BOOL Packet_SMSG_MULTIPLE_PACKETS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_MoveMode(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_MSG_MOVE_TIME_SKIPPED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_COMPRESSED_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_FLIGHT_SPLINE_SYNC(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_MULTIPLE_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SplineMoveEffect(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SplineSpeedChange(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The moves of the units as the server sends them. */
namespace Units {
    BOOL HandleMonsterMovePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    BOOL HandleMovementPacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    BOOL HandleSpeedChangePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    void SetUpdateInfo(Unit unit, const CClientMoveUpdate& update, int32_t activeMover);
    int32_t OnMoveEvent(Unit unit, NETMESSAGE msgId, uint32_t eventTime, CDataStore* msg);
    int32_t OnSpeedChangeEvent(Unit unit, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    int32_t OnMoveModePacket(Unit unit, uint32_t time, NETMESSAGE msgId, CDataStore* msg);
    int32_t OnSplineMoveEffectPacket(Unit unit, NETMESSAGE msgId);
    int32_t OnSplineSpeedChange(Unit unit, NETMESSAGE msgId, float value);
    int32_t OnMoveUnRoot(Unit unit, uint32_t time, const CMovementStatus& status);
    int32_t OnUnitMoveEvent(Unit unit, uint32_t time, const CMovementStatus& status);
    int32_t OnKnockBack(Unit unit, uint32_t time, const CMovementStatus& status, CDataStore* msg);
    void OnKnockBackLocal(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg);
    void OnMonsterMove(Unit unit, CDataStore* msg, NETMESSAGE msgId, uint64_t transport, uint8_t seat, int32_t flush);
    void FaceTarget(Unit unit, const WOWGUID& target, int32_t flush);
    int32_t OnTurnStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t left);
    int32_t OnPitchStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t up);
    void OnTeleportAck(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg);
    extern float s_forcedRunSpeed;
    int32_t AckMessageHasValue(uint32_t msgId);
}
