#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_VEHICLECAMERA_C_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_VEHICLECAMERA_C_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "engine/math/C3Vector.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/units/Unit_C.h"

class CGObject_C;
class CGUnit_C;
class VehicleRec;
class VehicleSeatRec;
class CGInputControl;

class CVehicleCamera_C;

class CVehicleCameraHeap {
    public:
    uint32_t m_heapId;

    CVehicleCamera_C* New();
};

class CVehicleCamera_C {
    public:
    // Reconstructed camera timing phases;passenger state and CAMERA_FLAGS are separate.
    enum CAMERA_STATE : uint32_t {
        STATE_NONE = 0,
        STATE_ENTER_DELAY = 1,
        STATE_ENTERING = 2,
        STATE_ATTACHED = 3,
        STATE_EXIT_DELAY = 4,
        STATE_EXITING = 5,
    };

    enum CAMERA_FLAGS : uint32_t {
        FLAG_NONE = 0,
        FLAG_MOTION_TIMING_SET = 0x1,
        FLAG_POSITION_INTERPOLATION = 0x2,
        FLAG_SYNC_FACING = 0x4,
        FLAG_WORLD_STATE_UPDATED = 0x8,
        FLAG_FACING_INTERPOLATION = 0x10,
        FLAG_RESET_END_CHASERS = 0x20,
        FLAG_SAFE_POSITION_VALID = 0x40,
        FLAG_LOCKED = 0x80, // Held by SetTarget; 12213 IsLocked().
    };

    static CVehicleCameraHeap* s_cameraPool;
    static uint32_t s_cameraCount;

    static void InitSystem();
    static void UninitSystem();
    static CVehicleCamera_C* Create(CGUnit_C* unit, uint32_t time);
    static int32_t ConvertFromRawToWorld(float& facing, CGObject_C* relativeTo);
    static int32_t ConvertFromRawOrOffsetToWorld(C3Vector& position, CGObject_C* relativeTo);
    static int32_t ConvertFromWorldToRawOrOffset(C3Vector& position, CGObject_C* relativeTo);
    static int32_t ConvertSmoothFacingFromRawToWorld(float& facing, CGObject_C* relativeTo);
    static int32_t ConvertSmoothFacingFromWorldToRaw(float& facing, CGObject_C* relativeTo);

    uint32_t m_memHandle;
    CGUnit_C* m_unit;
    uint32_t m_flags;
    VehicleRec* m_vehicleRec;
    VehicleSeatRec* m_seatRec;
    C3Vector m_startWorldPos;
    C3Vector m_startRawPos;
    C3Vector m_curWorldPos;
    C3Vector m_safeCurWorldPos;
    float m_collideFraction;
    float m_collideVelocity;
    ChaserState m_rawPosChaser;
    ChaserState m_endPosChaser;
    float m_startFacing;
    float m_worldFacing;
    float m_facing;
    float m_targetFacing;
    CSmoothAngle m_rawFacingChaser;
    CSmoothAngle m_endFacingChaser;
    uint32_t m_motionDuration;
    uint32_t m_lastUpdateTime;
    CAMERA_STATE m_state;
    uint32_t m_transitionStartTime;
    uint32_t m_transitionDuration;
    WOWGUID m_targetGuid;
    WOWGUID m_nextCameraGuid;
    WOWGUID m_relativeToGuid;

    CVehicleCamera_C();
    uint64_t GetRelativeTo() const;
    int32_t WouldAddingNextCameraCreateLoop(const CVehicleCamera_C* next) const;
    void Destroy();
    bool IsLocked() const {
        return (this->m_flags & CAMERA_FLAGS::FLAG_LOCKED) != 0;
    }
    BOOL IsHierarchyChasingFacing() const;
    BOOL IsTransitioningFacing() const;
    int32_t UpdateTransitionFlags();
    float GetTransitionProgress(uint32_t time) const;
    int32_t AttachToHierarchy();
    void DetachFromHierarchy();
    void BeginTransition(uint32_t time);
    void ComputeSafeCurWorldPos();
    void Update(uint32_t time);
    C3Vector ComputeEndWorldPosition(CGUnit_C* target);
    void UpdatePosition(CGUnit_C* target, uint32_t time, float progress);
    void UpdateFacing(CGUnit_C* target, uint32_t time, float progress, CGObject_C* relativeTo);
    void UpdateWorldCameraState(uint32_t time, uint32_t duration);
    void SetTarget(WOWGUID target, WOWGUID next);
    void MaybeChangeTarget(CGUnit_C* vehicle, VehicleSeatRec* seat, int32_t exiting, WOWGUID& relativeTo);
    void OnPassengerTransitionMotionBegin(uint32_t time, uint32_t duration);
};

#endif
