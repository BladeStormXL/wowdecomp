#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"

class C3Spline_CatmullRom;
class C44Matrix;
class CDataStore;
class VehicleRec;
class VehicleSeatRec;

float CopySign(float value, float sign);
BOOL Packet_SMSG_PLAYER_VEHICLE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
float CalculateFacingTo(const C3Vector* from, const C3Vector* to);

/** Where a unit is and how it goes: on the ground, in the water, in the air, and how what is drawn follows it. */
namespace Units {
    Unit GetVehicleUnit(Unit unit);
    void UpdateAllSmoothFacing();
    extern VehicleSeatRec* s_vehiclePassengerCameraSeat;
    extern VehicleRec* s_vehiclePassengerCameraVehicle;
    extern uint32_t s_vehiclePassengerCameraActive;
    extern uint32_t s_flightStatusTime;
    C3Vector GetVelocity(Unit unit);
    bool CanSwim(Unit unit);
    bool IsSitting(Unit unit);
    BOOL IsOnFlyingSpline(Unit unit);
    BOOL IsOnSpline(Unit unit);
    BOOL IsSplineMover(Unit unit);
    bool IsStunned(Unit unit);
    BOOL IsJumping(Unit unit);
    BOOL CanMove(Unit unit);
    float GetPitch(Unit unit);
    float GetMaxCameraHeight(Unit unit);
    BOOL IsDeepInLiquid(Unit unit);
    uint32_t GetCanFly(Unit unit);
    BOOL IsSeatedInVehicle(Unit unit);
    bool IsInVehicle(Unit unit);

    inline uint32_t IsVehicleExitVoluntary(Unit unit) {
        return unit.State().m_movement->m_moveFlags2 & MovementFlags2::MOVEFLAG2_VEHICLE_EXIT_VOLUNTARY;
    }
    void BuildSmoothMatrix(Unit unit, C44Matrix& matrix);
    uint64_t GetCameraRelativeTo(Unit unit);
    BOOL IsRunning(Unit unit);
    C3Vector BuildSmoothPosition(Unit unit);
    void ResetSmoothFacing(Unit unit);
    float GetSmoothFacing(Unit unit);
    void UpdateSmoothFacing(Unit unit, float* facingOffset);
    C3Spline_CatmullRom* GetSpline(Unit unit);
    float GetSplineElapsedTime(Unit unit);
    float GetSplineDuration(Unit unit);
    C3Vector GetGroundNormal(Unit unit);
    BOOL IsInFrontOfTargetWithGuid(Unit unit, const WOWGUID& guid);
    void UpdateWorldTransform(Unit unit, float elapsed);
    void OnMoveUpdate(Unit unit, uint32_t time, int32_t spline, BOOL postInit);
    void UpdateFlightStatus(Unit unit, uint32_t time);
    void UpdateSwimmingStatus(Unit unit, uint32_t time, int32_t spline);
    void StartSwimming(Unit unit, uint32_t time, int32_t spline);
    void StopSwimming(Unit unit, uint32_t time, int32_t spline);
    float GetHeightAboveGround(Unit unit);
    void VehiclePassengerInit(Unit unit);
    void ComputeSmoothedSwimMatrix(Unit unit, C44Matrix* matrix, float elapsed, int32_t flying);
    void SmoothFacingAngle(Unit unit, float facing);
    bool IsVehiclePassengerSeated(Unit unit);
    const VehicleSeatRec* GetPassengerSeatRec(Unit unit);
    void PropagateSmoothFacing(Unit unit, float facing);
    BOOL IsSplashing(Unit unit, const C3Vector& position);
    void GetSwimMatrix(Unit unit, C44Matrix& matrix);
}
