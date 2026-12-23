#ifndef WOW_SOURCE_OBJECT_CPLAYERMOVEEVENT_H
#define WOW_SOURCE_OBJECT_CPLAYERMOVEEVENT_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"

struct CMovementStatus;

struct CPlayerMoveEvent {
    TSLink<CPlayerMoveEvent> link;
    uint32_t eventTime;
    PLAYER_MOVE_EVT eventId;
    C3Vector position;
    float facing;
    float pitch;
    uint32_t unknown_0024;
    WOWGUID transportGuid;
    uint32_t moveFlags; // MovementFlags
    uint16_t moveExtraFlags; // MovementFlags2
    uint16_t unknown_0036;
    uint32_t fallTime;
    float value;
    float launchDirY;
    float launchSpeed;
    float launchVerticalSpeed;
    uint32_t ackCounter;
    uint8_t hasMoveStatus; // Filled by FromMoveStatus; replayed through HeartBeat (name inferred).
    uint8_t needAck;
    uint8_t seat;
    uint8_t unknown_0053;
    uint32_t unknown_0054;

    void FromMoveStatus(const CMovementStatus& status);
};

#endif
