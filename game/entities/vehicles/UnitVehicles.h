#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"

class CDataStore;
class CVehicleCamera_C;
class VehicleRec;
class VehicleSeatRec;
struct CClientObjCreate;

/** A unit as a vehicle, and as somebody who rides one. */
namespace Units {
    void VehiclePassengerUpdateWorldCameraState(Unit unit, VehicleRec* vehicleRec, VehicleSeatRec* seatRec, uint32_t startTime, uint32_t endTime);
    void VehiclePassengerUpdateWorldCameraStateInstantly(Unit unit);
    void VehiclePassengerInitWorldCameraState();
    void UpdateVehicleUISliders(Unit unit, const VehicleRec* vehicleRec);
    void DestroyVehicleData(Unit unit, int32_t removePassengers);
    void SignalPlayerLosesVehicleDataEvent(Unit unit);
    void VehiclePassengerOnUninit(Unit unit);
    BOOL HasVehicleTransport(Unit unit);
    uint32_t IsStrafingDisabled(Unit unit);
    uint32_t IsVehicleCurrentlyUnstoppable(Unit unit);
    Unit FindRootVehicle(Unit unit, Unit stop);
    Unit GetRootVehicleUnit(Unit unit);
    void PlayVehicleExitEndAnimation(Unit unit, const VehicleSeatRec* seat, uint32_t anim);
    Unit FindRootVehicleOfPassengerChain(Unit unit, Unit stop);
    BOOL VehiclePassengerIsTransitionAllowed(Unit unit, const VehicleSeatRec* seat, BOOL checkSeat);
    BOOL ShouldUseVehicleSeatExitAnimation(Unit unit, const VehicleSeatRec* seat);
    bool IsVehiclePreventingTurning(Unit unit);
    bool IsAlteredFormTransitionPreventingMovement(Unit unit);
    void ConvertVehicleCameraRelativeFacingToTransportRelativeFacing(Unit unit, float& facing);
    void SetVehicleExitVoluntary(Unit unit, BOOL enable);
    void VehicleExit(Unit unit);
    void VehiclePrevSeat(Unit unit);
    void VehicleNextSeat(Unit unit);
    int32_t SwitchToVehicleSeat(Unit unit, Unit vehicle, int32_t virtualSeat);
    void CheckVehicleExitOnCast(Unit unit);
    void OnDismissControlledVehicleLocal(Unit unit, uint32_t eventTime);
    void OnChangeSeatsOnControlledVehicleLocal(Unit unit, uint32_t eventTime, WOWGUID transport, uint8_t seat);
    void CreateVehicleData(Unit unit, const CClientObjCreate* create, int32_t vehicleId);
    CVehicleCamera_C* CreateVehicleCamera(Unit unit);
    void SignalPlayerGainsVehicleDataEvent(Unit unit);
    void DestroyVehicleCamera(Unit unit);
    void OnVehicleCameraPossiblyNeeded(Unit unit);
    void OnVehicleCameraPossiblyUnneeded(Unit unit);
    void VehiclePassengerOnUpdateTransport(Unit unit, WOWGUID transport, uint8_t seat, BOOL deferred);
    int32_t VehiclePassengerStartWaitingForVehicleTransitionAnim(Unit unit, uint64_t transport, uint8_t seat);
    int32_t DeferVehicleTransitionSpline(Unit unit, CDataStore* msg, uint64_t transport, uint8_t seat);
    int32_t VehiclePassengerShouldWaitForVehicleTransitionAnim(Unit unit, uint64_t transport, uint8_t seat);
}
