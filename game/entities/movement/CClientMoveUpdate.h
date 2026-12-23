#ifndef WOW_SOURCE_OBJECT_CCLIENTMOVEUPDATE_H
#define WOW_SOURCE_OBJECT_CCLIENTMOVEUPDATE_H

#include <cstddef>
#include <cstdint>
#include "game/entities/movement/CMovementStatus.h"
#include "game/entities/movement/SplineMove.h"

struct CClientMoveUpdate {
    CMovementStatus status;
    float walkSpeed;
    float runSpeed;
    float runBackSpeed;
    float swimSpeed;
    float swimBackSpeed;
    float flightSpeed;
    float flightBackSpeed;
    float turnRate;
    float pitchRate;
    uint32_t unknown_0084;
    CMoveSpline moveSpline;

    static void Skip(CDataStore* msg);
};

CDataStore& operator>>(CDataStore& msg, CClientMoveUpdate& update);

#endif
