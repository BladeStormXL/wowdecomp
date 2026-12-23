#ifndef WOW_SOURCE_OBJECT_CMOVEMENTSTATUS_H
#define WOW_SOURCE_OBJECT_CMOVEMENTSTATUS_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"

class CDataStore;

struct CMovementStatus {
    uint32_t gameTime;
    uint32_t unknown_0004;
    WOWGUID transportGuid;
    uint32_t moveFlags; // MovementFlags
    uint16_t moveExtraFlags; // MovementFlags2
    uint8_t transportSeat;
    uint8_t uint17;
    C3Vector transportPosition;
    float transportFacing;
    C3Vector position;
    float facing;
    float pitch;
    uint32_t fallTime;
    float zSpeed;
    float sinAngle;
    float cosAngle;
    float xySpeed;
    float splineElevation;
    uint32_t transportTime;
    uint32_t transportTime2;
    float unknown_005C;

    static uint32_t Skip(CDataStore* msg);

    CMovementStatus();
};

CDataStore& operator>>(CDataStore& msg, CMovementStatus& status);
CDataStore& operator<<(CDataStore& msg, const CMovementStatus& status);

#endif
