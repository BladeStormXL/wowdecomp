#include "game/entities/movement/Movement_C.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/C4Quaternion.h"
#include "game/entities/movement/MovementGlobals.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/game-objects/GameObjects.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/world/World.h"

static TSExplicitList<MovingTransport, offsetof(MovingTransport, m_link)> s_transports;

void MovementAddTransport(MovingTransport& transport) {
    STORM_ASSERT(!s_transports.IsLinked(&transport));

    s_transports.LinkToTail(&transport);
}

int32_t MovementAddToTransport(CPassenger* passenger, WOWGUID transport, int32_t reason) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 0;
    }

    return object->AddPassenger(passenger, reason);
}

CMovementGlobals* MovementGetGlobals() {
    return ClntObjMgrGetMovementGlobals();
}

void MovementSetGlobals(CMovementGlobals* globals) {
    ClntObjMgrSetMovementGlobals(globals);
}

float MovementGetTransportFacing(WOWGUID transport) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        DebugLog("Failed to dereference transport! Provided GUID 0x%016I64X", transport);
        return 0.0f;
    }

    return object->GetFacing();
}

int32_t MovementGetTransportMtxSafe(WOWGUID transport, C44Matrix* matrix) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        *matrix = object->GetMatrix();
        return 1;
    }

    matrix->Identity();
    return 0;
}

int32_t MovementGetTransportMtxX(WOWGUID transport, C44Matrix* matrix, WOWGUID owner, const char* file, int32_t line) {
    if (MovementGetTransportMtxSafe(transport, matrix)) {
        return 1;
    }

    DebugLog("Failed to dereference transport! Provided GUID 0x%016I64X from %s(%d)", transport, file, line);
    return 0;
}

void MovementGetTransportQuat(WOWGUID transport, C4Quaternion* quat) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        *quat = object->GetRotation();
        return;
    }

    DebugLog("Failed to dereference transport! Provided GUID 0x%016I64X", transport);
    quat->x = 0.0f;
    quat->y = 0.0f;
    quat->z = 0.0f;
    quat->w = 1.0f;
}

int32_t MovementInsideTransport(WOWGUID transport, const C3Vector& point) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 0;
    }

    return object->IsPointInside(point);
}

void MovementMoveTransports(uint32_t time, uint32_t elapsed) {
    for (MovingTransport* transport = s_transports.Head(); transport; transport = s_transports.Next(transport)) {
        GameObjects::UpdateMovement(GameObject::From(transport->m_object), time, elapsed);
    }
}

void MovementNotifyTransportUnitRemoved(WOWGUID passenger, WOWGUID transport, uint8_t seat) {

    if (transport.IsVehicle() || transport.IsPlayer()) {
        Unit unit = Unit::Find(transport);

        if (unit && unit.State().m_vehicle) {
            unit.State().m_vehicle->UpdateFreeSeatMask();
        }
    }
}

void MovementNotifyZoneMgr(WOWGUID guid) {
}

int32_t MovementObjIsTransport(WOWGUID guid) {
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 0;
    }

    return object->IsTransport();
}

void MovementRemoveTransport(MovingTransport& transport) {
    STORM_ASSERT(s_transports.IsLinked(&transport));

    s_transports.UnlinkNode(&transport);
}

int32_t MovementGetLastUpdateTime(uint32_t* time) {
    CMovementGlobals* globals = MovementGetGlobals();

    if (!globals || !(globals->m_flags & CMovementGlobals::FLAG_INITIALIZED)) {
        return 0;
    }

    *time = globals->GetLastUpdateTime();

    return 1;
}

void MovementDelSpline(CMoveSpline* spline) {
    if (spline) {
        delete spline;
    }
}

void MovementUpdateCameraYaw(WOWGUID guid, WOWGUID transport) {
    if (transport.IsVehicle() || transport.IsPlayer()) {
        return;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();
    STORM_ASSERT(camera);

    if (camera->m_targetGUID == guid) {
        camera->MakeRelativeTo(transport);
    }
}

void MovementUpdateWorld(WOWGUID guid, const C3Vector& position, int32_t preload) {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera->m_targetGUID == guid) {
        if (preload) {
            World::Preload(position, 1);
        } else {
            World::Update(position);
        }

        CGObject_C::UpdateAllWorldObjects();
    }
}

CMoveSpline* MovementNewSpline() {
    return new (SMemAlloc(sizeof(CMoveSpline), __FILE__, __LINE__, 0)) CMoveSpline();
}

// Name from the 4.1 symbols (CMovement_C::GetCurrUpdateTime(void), static).
uint32_t CMovement_C::GetCurrUpdateTime() {
    return ClntObjMgrGetMovementGlobals()->currUpdateTime;
}

void MovementSetTransportUpdateTime(uint32_t time) {
    CMovementGlobals* globals = MovementGetGlobals();
    STORM_ASSERT(globals);
    globals->m_transportTime2 = globals->m_transportTime;
    globals->m_transportTime = time;
}
