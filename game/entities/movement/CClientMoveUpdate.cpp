#include "engine/base/CDataStore.h"
#include "game/entities/movement/CClientMoveUpdate.h"
#include "game/entities/objects/Types.h"

void CClientMoveUpdate::Skip(CDataStore* msg) {
    uint32_t moveFlags = CMovementStatus::Skip(msg);

    void* data;
    msg->GetDataInSitu(data, 36);

    if (moveFlags & MOVEMENTFLAG_SPLINE_ENABLED) {
        CMoveSpline::Skip(msg);
    }
}

CDataStore& operator>>(CDataStore& msg, CClientMoveUpdate& update) {
    (msg >> update.status).Get(update.walkSpeed).Get(update.runSpeed).Get(update.runBackSpeed).Get(update.swimSpeed).Get(update.swimBackSpeed).Get(update.flightSpeed).Get(update.flightBackSpeed).Get(update.turnRate).Get(update.pitchRate);

    if (update.status.moveFlags & MOVEMENTFLAG_SPLINE_ENABLED) {
        msg >> update.moveSpline;

        // A spline without a path cannot be followed: the unit is placed as one that has no spline.
        if (update.moveSpline.spline.pointCount < MIN_SPLINE_POINTS) {
            update.status.moveFlags &= ~MOVEMENTFLAG_SPLINE_ENABLED;
        }
    }

    return msg;
}
