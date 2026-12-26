#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"

class C44Matrix;
struct CVar;

struct ClickToMoveActionInfo {
    uint8_t m_enabled;
    uint8_t unknown_0001[3];
    float m_stopDistanceSq;
    uint8_t m_detectStuck;
    uint8_t m_ignoreInteractRange;
    uint8_t unknown_000A[2];
};

class ClickToMove {
    public:
    uint32_t unknown_0000;
};

/** The character walking by itself: to where the player clicked, to a target, behind somebody. */
namespace Units {
    // Click-to-move tracking state.
    enum TRACKING_FLAGS : uint32_t {
        TRACKING_FLAG_NONE = 0x0,
        TRACKING_FLAG_SELF_MOVE = 0x1, // Set while Tracking* issues its own local move, turn or pitch, so the local handlers keep the target.
        TRACKING_FLAG_FACING_REACHED = 0x2,
        TRACKING_FLAG_PITCH_REACHED = 0x4,
    };
    extern uint32_t s_trackingType;
    extern float s_trackingFacing;
    extern CVar* s_cvPathingDistTolerance;
    extern C3Vector s_trackingPosition;
    extern float s_trackingDirection;
    extern float s_unknown_CA11D0;
    extern uint32_t s_trackingStuckCount;
    extern WOWGUID s_trackingGUID;
    extern uint32_t s_trackingFlags; // TRACKING_FLAGS
    uint32_t GetTrackingType();
    float GetTrackingTurn();
    float ComputeTrackingElevationAngle(const C3Vector& position, const C3Vector& target);
    BOOL IsAutoTracking(Unit unit);
    bool IsActiveMoverTracking(Unit unit, uint32_t typeMask);
    void TrackingMakeRelativeTo(Unit unit, const C44Matrix* transform, float facing);
    void SetTrackingDirection(Unit unit, const C3Vector& direction);
    void HandlePendingTrackEvents(Unit unit);
    bool IsMovingToward(Unit unit, CGObject_C* unitptr);
    void RenderAutoTrackCursor(Unit unit);
    void ClearTrackingTarget(Unit unit, bool faceTarget, bool stopMovement);
    void HandleTracking(Unit unit, float drunkness, float turnOffset);
    bool SetTrackingTarget(Unit unit, const WOWGUID& target, int32_t type);
    void TrackingStopMove(Unit unit, uint32_t time);
    bool CanMoveTo(Unit unit, int32_t action, const C3Vector& position);
    bool GetInteractDistanceOfAction(Unit unit, int32_t action, const WOWGUID& guid, float* distance);
    bool IsValidFollowTarget(Unit unit, Unit other);
    void HandleTrackingMoveThreshold(Unit unit);
    void TrackingStartMove(Unit unit, uint32_t time);
    void TrackingSetPitch(Unit unit, uint32_t time, float pitch);
    void TrackingSetTurn(Unit unit, uint32_t time, float facing);
    bool HandleTrackingPitch(Unit unit, float targetZ, float z, float pitch, float maxStep, uint32_t time, bool* overshoot);
    bool HandleTrackingFacing(Unit unit, float facing, float maxTurn, uint32_t time);
    extern WOWGUID s_pendingInteractTarget;
    extern WOWGUID s_pendingSkinTarget;
    extern WOWGUID s_pendingUseObject;
    extern WOWGUID s_pendingLootTarget;
    extern WOWGUID s_pendingAttackTarget;

    // What a click asks of the active mover, which may be a creature the own character leads.

    bool ClickToMove(Unit unit, int32_t type, const WOWGUID* guid, const C3Vector* position, float facing);
    bool CTMFace(Unit unit, float facing);
    bool CTMClickTerrain(Unit unit, const C3Vector& position);
    bool CTMInteractGO(Unit unit, const WOWGUID& guid, float range);
    bool CTMAttackUnit(Unit unit, Unit other);
}
