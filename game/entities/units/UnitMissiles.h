#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"

class C2Vector;
class CAaSphere;
class CM2Model;
class PendingSpellCastData;
class SpellRec;
class VehicleRec;
struct CMapEntity;
struct MissileCollisionData;
struct SpellCastTargetPoint;

int32_t MissileTrajectoryObjectCallback(void* param, uint32_t flags, uint64_t param64, uintptr_t param32);

/** The missiles a unit sends. */
namespace Units {
    void UpdateMissileTrajectoryTargeting();
    void StopMissileTrajectoryTargeting();
    void RenderMissileTrajectoryTargetingTexture();
    extern uint32_t s_missileTrajectoryTargetingSpell;
    extern uint32_t s_pitchMissileTrajectoryTargetingNextFrame;
    extern CMapEntity* s_trajectoryWorldObjects[2];
    extern CM2Model* s_trajectoryModels[2];
    extern C3Vector* s_trajectoryPoints;
    void PitchMissileTrajectoryTargetingNextFrame();
    void SetMissileTrajectoryTargetingSpell(uint32_t spellId);
    void InitMissileTrajectorySystem();
    void ShutdownMissileTrajectorySystem();
    void PreStartUpdatingMissileTrajectory(Unit unit, int32_t spellId, uint32_t castId);
    void StartUpdatingMissileTrajectory(Unit unit, int32_t spellId, uint32_t start, uint32_t end);
    void StopUpdatingMissileTrajectory(Unit unit, int32_t spellId);
    BOOL IsUpdatingMissileTrajectory(Unit unit);
    BOOL IsMissileTrajectoryUpdateWaitingForMissileRelease(Unit unit);
    void SendFinalMissileTrajectoryUpdate(Unit unit);
    int32_t ComputeMissileTrajectory(Unit unit, const SpellRec* spell, float* pitch, float* speed, C3Vector* launch, C3Vector* impact, float* time, C3Vector* points, uint32_t* count, int32_t preview);
    void GetMissileCollisionSphere(Unit unit, CAaSphere* sphere, const C2Vector& direction);
    void CorrectTrajectoryOfPendingMissiles(Unit unit, uint8_t castId, const C3Vector* impact, float pitch, float speed, float time);
    int32_t OverrideMissileFirePos(Unit unit, C3Vector* position, const SpellRec* spell);
    C3Vector GetMissileFirePosition(Unit unit);
    void OnRemoteMissileTrajectoryCollision(Unit unit, MissileCollisionData* data);
    void UpdateMissileTrajectory(Unit unit);
    void ReleaseMissiles(Unit unit);
    void ReleaseMissiles(Unit unit, const C3Vector& position);
    void StartMissileTrajectoryTargeting(Unit unit, const VehicleRec* vehicleRec);
    void CreateMissile(Unit unit, const SpellCastTargetPoint* point, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay);
    void CreateMissile(Unit unit, const TSStackArray<SpellCastTargetPoint>* points, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay);
    void CreateMissile(Unit unit, const WOWGUID* target, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, int32_t hit, MISS_REASON missReason, MISS_REASON reflectResult, const SpellVisualRec* rec, int32_t spellId, const TSStackArray<WOWGUID>* targets, const TSStackArray<MISS_REASON>* missReasons, const TSStackArray<MISS_REASON>* reflectResults, uint32_t delay);
    void DeleteMissiles(Unit unit);
}
