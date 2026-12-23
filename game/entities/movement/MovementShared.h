#ifndef WOW_SOURCE_OBJECT_MOVEMENTSHARED_H
#define WOW_SOURCE_OBJECT_MOVEMENTSHARED_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/network/Types.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/movement/Passenger.h"

class C44Matrix;
class CMoveSpline;
struct CMovementStatus;

class CMovementShared : public CPassenger {
    public:
    // Runtime integration selector built by PlotUnitMovement, separate from MovementFlags.
    enum PLOT_MOVEMENT_FLAGS : uint32_t {
        PLOT_NONE                = 0,
        PLOT_FORWARD_BACKWARD    = 0x01,
        PLOT_TURN                = 0x02,
        PLOT_STRAFE              = 0x04,
        PLOT_PITCH               = 0x08,
        PLOT_ASCEND_DESCEND      = 0x10,
    };

    void ResetFallOnControlLoss();
    void Disable();
    using CPassenger::GetPosition;

    static float s_terminalVelocity;
    static float s_safeFallTerminalVelocity;
    static float s_twoPi;

    static float __stdcall CalcFallDistance(float time, int32_t safeFall, float velocity);
    static void StopAllLogging();
    static float TimeToFallDistance(float distance, int32_t safeFall);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug features (CollisionInfo_Debug.cpp): the 0.5.3 / 0.9.1 CMovement movement logs, stripped from 3.3.5.
    static void LogWrite(const char* format, ...);
    static void FallLogWrite(const char* format, ...);
    static void BothLogWrite(const char* format, ...);
#endif

    TSLink<void> m_globalUnitsLink;
    C3Vector m_groundNormal;
    uint32_t m_flags; // MovementFlags
    uint16_t m_moveFlags2; // MovementFlags2
    uint8_t m_transportSeat;
    uint8_t unknown_004B;
    C3Vector m_anchorPos;
    float m_anchorFacing;
    float m_anchorPitch;
    uint32_t m_anchorElapsedMs;
    C3Vector m_moveDir;
    C2Vector m_moveDir2D;
    float m_pitchCos;
    float m_pitchSin;
    uint32_t m_fallTimeMs;
    float m_fallStartZ;
    float m_stepUpStartZ;
    float m_currentSpeed;
    float m_walkSpeed;
    float m_runSpeed;
    float m_runBackSpeed;
    float m_swimSpeed;
    float m_swimBackSpeed;
    float m_flightSpeed;
    float m_flightBackSpeed;
    float m_turnRate;
    float m_pitchRate;
    float m_hoverHeight;
    float m_fallVelocity;
    CMoveSpline* m_spline;
    uint32_t m_statusTimeMs;

    CMovementShared(const WOWGUID& transportGuid, const C3Vector& position, float facing, const WOWGUID& ownerGuid);
    void CalcCurrentSpeed(BOOL force);
    void CalcDirection();
    void CalcDirection(BOOL force);
    float CalcFallStartElevation(uint32_t time) const;
    float CalcSplineHeight(uint32_t time, float z) const;
    float CalcTimeFallen(float distance, int32_t upward) const;
    BOOL CanCollideWhileFlying() const;
    int32_t ChangeFlightBackSpeed(float speed);
    int32_t ChangeFlightSpeed(float speed);
    int32_t ChangePitchRate(float rate);
    int32_t ChangeRunBackSpeed(float speed);
    int32_t ChangeRunSpeed(float speed);
    int32_t ChangeSwimBackSpeed(float speed);
    int32_t ChangeSwimSpeed(float speed);
    int32_t ChangeTurnRate(float rate);
    int32_t ChangeWalkSpeed(float speed);
    void AddSpline(const C3Vector& position);
    void ClearSplineEnabled();
    void RemoveSpline();
    void ComputeSplineDurationModifier(float progress);
    int32_t EnableGravity(BOOL enable);
    void FeatherFall(BOOL enable);
    void ForceStopMove(int32_t tryFall);
    void ForceStopStrafe();
    float GetBaseSpeed(int32_t walk) const;
    C3Vector GetDirection() const;
    float GetDistanceFallen() const;
    float GetFeatherFallVelocity() const;
    C3Vector GetGroundNormal() const;
    float GetModifiedSplineDuration() const;
    NETMESSAGE GetMoveEventMsgId(uint32_t oldFlags, BOOL ignoreJump) const;
    void GetMoveStatus(NETMESSAGE msgId, uint32_t gameTime, CMovementStatus* status) const;
    C3Vector GetPosition() const;
    void Hover(BOOL enable);
    BOOL IsFalling() const;
    BOOL IsFallingSwimmingFlying() const;
    BOOL IsGravityDisabled() const;
    BOOL IsJumpingUp() const;
    int32_t Jump(int32_t checkHover);
    BOOL IsOnFallingSpline() const;
    BOOL IsSplineFlyer() const;
    BOOL IsOnParabolicSpline() const;
    BOOL IsSplineMover() const;
    BOOL IsSplineFlyerOrFlyingOrSwimming() const;
    BOOL IsSplineFlyerOrHovering() const;
    BOOL IsSplineFlyerOrHoveringFlyingOrSwimming() const;
    BOOL IsSplineFlyerOrSwimmingOrSafeFalling() const;
    C3Vector GetDestination() const;
    void PlotAscendDescend(float dt, C3Vector* move) const;
    float PlotFacing(float dt) const;
    void PlotHorzCircularPosition(float dt, C3Vector* move) const;
    float PlotPitch(float dt) const;
    void PlotSpiralPosition(float dt, C3Vector* move) const;
    void PlotStraight(float dt, C3Vector* move) const;
    void OnSpline(uint32_t timePassed, const C3Vector* points, uint32_t pointCount, uint32_t duration, uint32_t splineFlags, uint32_t splineId);
    uint32_t PlotUnitMovement(uint32_t time, C3Vector* move);
    uint32_t PlotUnitMovement(uint32_t time, C3Vector* move, float* facing, float* pitch) const;
    void PlotVertCircularPosition(float dt, C3Vector* move) const;
    void PostFeatherFall();
    float RelDistanceFallen(uint32_t time) const;
    float RelDistanceFallen(uint32_t time, float z) const;
    void ResetSpline(uint32_t splineId, uint32_t splineFlags);
    void SetAnimTierInTrans(BOOL enable);
    void SetFacing(float facing);
    void SetJumpSplineInAir(BOOL enable);
    int32_t SetPitch(float pitch);
    void SetRawFacing(float facing);
    void SetRunMode(int32_t run);
    void SetSplineEnabled();
    void SetVehicleExitVoluntary(BOOL enable);
    int32_t StartAscensionDescension(int32_t ascend);
    int32_t StartFalling(float velocity);
    int32_t StartFlight();
    int32_t StartMove(int32_t forward, BOOL force);
    void StartPitch(int32_t up);
    int32_t StartStrafe(int32_t left);
    void StartSwim();
    void StartTurn(int32_t left);
    int32_t StopAscensionDescension();
    void StopFalling();
    void StopFallingAlwaysAnchor();
    void StopFlying();
    int32_t StopMove();
    int32_t StopMove(uint32_t moveFlags);
    int32_t StopPitch();
    int32_t StopStrafe();
    int32_t StopStrafe(uint32_t moveFlags);
    void StopSwim();
    int32_t StopTurn();
    float TimeToJumpPeak() const;
    void TryRoot();
    int32_t TryStartFalling();
    void UnRoot(int32_t tryFall);
    void UpdateAnchors(BOOL force);
    void UpdateBaseStatus(const CMovementStatus& status);
    void UpdateFallState(const CMovementStatus& status);
    void UpdateFallingFar();
    uint64_t UpdateTransportStatus(const CMovementStatus& status);
    void WalkOnWater(BOOL enable);
    void Teleport(const C3Vector& position, float facing, int32_t removeSpline);
    void TransformSpline(const C44Matrix& matrix, float facing);
    void TransportTransform(const C44Matrix& matrix, float facing, const C3Vector& oldPosition);
    float RemoveFromTransportFinish(const C44Matrix& matrix, float facing, const C3Vector& oldPosition);
    float AddToTransport(WOWGUID transport, C44Matrix* inverse, C44Matrix* transportMatrix);
    float RemoveFromTransport(C44Matrix* matrix);
    void ConvertCurrentSplineToLoopingSpline(uint32_t timePassed);
    uint32_t PlotUnitSplineMovement(uint32_t time, C3Vector* position);
};

int32_t AckMessageNeedsIndex(uint32_t msgId);
BOOL IsAckMessage(uint32_t msgId);
BOOL IsMessageAllowedWhileOnSpline(uint32_t msgId);

#endif
