#ifndef WOW_SOURCE_UIUTIL_CAMERA_H
#define WOW_SOURCE_UIUTIL_CAMERA_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/CRange.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/C34Matrix.h"
#include "engine/storm/stpl.h"
#include "engine/base/Handle.h"
#include "game/entities/objects/WGUID.h"
#include "game/world/camera/CSimpleCamera.h"
#include "game/ui/input/Types.h"
#include "engine/graphics/camera/CameraInt.h"
#include "engine/services/Types.h"

class CGObject_C;
class CGUnit_C;
class CM2Model;
class CRect;
class CVehicleCamera_C;
struct CVar;

struct CameraView {
    float m_distance;
    float m_pitch;
    float m_yaw;

    // Component order follows the distance/pitch/yaw CVar columns.
    float& Component(uint32_t component) {
        switch (component) {
            case 0: return m_distance;
            case 1: return m_pitch;
            default: return m_yaw;
        }
    }

    const float& Component(uint32_t component) const {
        switch (component) {
            case 0: return m_distance;
            case 1: return m_pitch;
            default: return m_yaw;
        }
    }
};

class CAMERA_DEFAULTS {
    public:
    const char* m_values [3];
};

class CAMERA_SMOOTH {
    public:
    uint32_t m_startTimeMs;
    float m_rate;
    float m_target;
    float m_startValue;
    float m_param3;
    float m_param4;
};

struct CameraShake : public TSLinkedNode<CameraShake> {
    CGCameraShakeType m_type;
    CGCameraDir m_dir;
    float m_amplitude;
    float m_frequency;
    float m_duration;
    float m_timeOffset;
    float m_damping;
    C3Vector m_position;
    uint32_t m_startTime;
};

class CGInputControl;

class CGCamera : public CSimpleCamera {
    public:
    // Vehicle override selector;other raw values keep the user-style fallback.
    // cameraView values, from s_cameraViewModeNames.
    enum VIEW_MODE : int32_t {
        VIEW_FIRST_PERSON = 0,
        VIEW_THIRD_PERSON_A = 1,
        VIEW_THIRD_PERSON_B = 2,
        VIEW_THIRD_PERSON_C = 3,
        VIEW_THIRD_PERSON_D = 4,
        VIEW_THIRD_PERSON_E = 5,
        VIEW_COMMENTATOR = 6,
        VIEW_BARBER_SHOP = 7,
        MAX_CAMERA_VIEWS,
    };

    // SetView blendStyle (cameraViewBlendStyle). Names inferred from SetView:
    // 1 smooths to the view, 2 snaps to it, 0 does neither.
    enum VIEW_BLEND_STYLE : int32_t {
        VIEW_BLEND_NONE = 0,
        VIEW_BLEND_SMOOTH = 1,
        VIEW_BLEND_INSTANT = 2,
    };

    // SetView transition. Names inferred from SetTelescope, the only caller
    // passing non-zero values.
    enum VIEW_TRANSITION : int32_t {
        VIEW_TRANSITION_NONE = 0,
        VIEW_TRANSITION_TELESCOPE_ENTER = 1,
        VIEW_TRANSITION_TELESCOPE_LEAVE = 2,
    };

    enum VEHICLE_TRACKING_STYLE : uint32_t {
        TRACKING_USER_STYLE = 0,
        TRACKING_IGNORE_FACING = 1,
        TRACKING_FOLLOW_FACING = 2,
    };

    enum MOTION_FLAGS : int32_t {
        FLAG_MOTION_NONE = 0,
        FLAG_MOVE_IN_ACTIVE = 0x1,
        FLAG_MOVE_IN_STOP_REQUESTED = 0x2,
        FLAG_MOVE_OUT_ACTIVE = 0x4,
        FLAG_MOVE_OUT_STOP_REQUESTED = 0x8,
        FLAG_MOVE_RIGHT_ACTIVE = 0x10,
        FLAG_MOVE_RIGHT_STOP_REQUESTED = 0x20,
        FLAG_MOVE_LEFT_ACTIVE = 0x40,
        FLAG_MOVE_LEFT_STOP_REQUESTED = 0x80,
        FLAG_MOVE_UP_ACTIVE = 0x100,
        FLAG_MOVE_UP_STOP_REQUESTED = 0x200,
        FLAG_MOVE_DOWN_ACTIVE = 0x400,
        FLAG_MOVE_DOWN_STOP_REQUESTED = 0x800,
        FLAG_MOVE_IN_MASK = 0x3,
        FLAG_MOVE_OUT_MASK = 0xC,
    };

    // Reconstructed names from 3.3.5 runtime writers/readers; not packet or model-file flags.
    enum STATE_FLAGS : uint32_t {
        STATE_NONE                           = 0x00000000u, // No runtime state bits.
        STATE_FREE_LOOK                      = 0x00000001u, // SetModeFreeLook / SetModeNormal.
        STATE_UNDERWATER_INITIALIZED         = 0x00000002u, // CheckUnderwater has sampled the liquid state.
        STATE_LOADED                         = 0x00000004u, // Target or model camera setup has finished.
        STATE_TELESCOPE                      = 0x00000008u, // Telescope view is active.
        STATE_INITIALIZED                    = 0x00000010u, // Constructor setup finished; cleared before destruction.
        STATE_FREE_LOOK_DISABLED             = 0x00000020u, // DisableFreeLook gate used by custom-view smoothing.
        STATE_VIEW_MODIFIED                  = 0x00000040u, // Mouse/zoom motion changed the current preset view.
        STATE_HEIGHT_INITIALIZED             = 0x00000080u, // First height request snaps instead of interpolating.
        STATE_TRACKING                       = 0x00000100u, // UpdateTrackingState is tracking a target.
        STATE_BOBBING                        = 0x00000200u, // Movement bobbing is active.
        STATE_UNCONTROLLED                   = 0x00001000u, // Uncontrolled target holds an ignore-facing reference.
        STATE_TRACKING_IGNORES_FACING        = 0x00002000u, // Tracking holds its own ignore-facing reference.
        STATE_FREE_LOOK_FACING               = 0x00004000u, // Use m_freeLookYaw when restoring target facing.
        STATE_TELESCOPE_ENTERING             = 0x00008000u, // Telescope entry fade/FoV transition.
        STATE_DISTANCE_COLLISION             = 0x00010000u, // World collision shortened camera distance.
        STATE_HEIGHT_COLLISION               = 0x00020000u, // World collision shortened the vertical probe.
        STATE_LIQUID_SURFACED                = 0x00100000u, // Target is in the shallow/surface side of the liquid test.
        STATE_LIQUID_SUBMERGED               = 0x00200000u, // Liquid depth exceeds target height minus the margin.
        STATE_SMOOTH_FLYING_HEIGHT           = 0x00400000u, // m_smoothFlyingHeight interpolation is active.
        STATE_MOUNT_HEIGHT_INITIALIZED       = 0x00800000u, // Mount-height fallback has been sampled for this target.
        STATE_SMOOTH_YAW                     = 0x01000000u, // m_smoothYaw interpolation is active.
        STATE_SMOOTH_PITCH                   = 0x02000000u, // m_smoothPitch interpolation is active.
        STATE_SMOOTH_DISTANCE                = 0x04000000u, // m_smoothDistance interpolation is active.
        STATE_SMOOTH_TARGET_OFFSET           = 0x08000000u, // m_smoothTargetOffset interpolation is active.
        STATE_SMOOTH_GROUND_TILT             = 0x10000000u, // m_smoothGroundTilt interpolation is active.
        STATE_SMOOTH_HEIGHT                  = 0x20000000u, // m_smoothHeight interpolation is active.
        STATE_SMOOTH_FOV                     = 0x40000000u, // m_smoothFoV interpolation is active.
        STATE_TELESCOPE_LEAVING              = 0x80000000u, // Telescope exit fade/FoV transition.
        // No active writer/reader for bits 10, 11, 18 or 19 in the reviewed client.
        STATE_COLLISION_MASK = STATE_DISTANCE_COLLISION | STATE_HEIGHT_COLLISION,
        STATE_LIQUID_MASK = STATE_LIQUID_SURFACED | STATE_LIQUID_SUBMERGED,
        STATE_TELESCOPE_TRANSITION_MASK = STATE_TELESCOPE_ENTERING | STATE_TELESCOPE_LEAVING,
    };

    enum FLAGS : uint32_t {
        FLAG_NONE                            = 0x00000000u, // No behavior overrides.
        FLAG_AUTO_INTERACT                   = 0x00000001u, // Cached autoInteract setting.
        FLAG_TARGET_FREE_LOOK                = 0x00000002u, // SetTarget requested free-look mode.
        FLAG_PRESERVE_FREE_LOOK_FACING       = 0x00000004u, // SyncFreeLookFacing retains its free-look facing after clamping.
        FLAG_VEHICLE_ZOOM_MIN                = 0x00000008u, // Vehicle-seat minimum zoom override is present.
        FLAG_VEHICLE_ZOOM_MAX                = 0x00000010u, // Vehicle-seat maximum zoom override is present.
        FLAG_VEHICLE_EXIT_ZOOM               = 0x00000020u, // Vehicle exit zoom distance override is present.
        FLAG_ZOOM_TO_DISTANCE                = 0x00000040u, // ZoomToDistance motion is active.
        FLAG_MOUNT_CAMERA_POSITION           = 0x00000080u, // Mount CameraPosition event supplies the target heights.
        // The reviewed runtime uses only the low eight bits.
    };

    void ResetView(int32_t view);
    void SetView(int32_t newView, int32_t blendStyle, int32_t transition);
    C3Vector BumpCameraPositionFromLiquid(const C3Vector& target, float distance, const C3Vector& position);
    BOOL CanSmoothTarget();
    BOOL CanSmoothYaw(float yawMin, float yawMax);
    void RunBobs(C3Vector& offset);
    void UpdateTargetSmoothing(CGObject_C* target, uint32_t time);
    void UpdateUncontrolledState(int32_t uncontrolled);
    void UpdateVehiclePitchOffset(uint32_t time);
    void UpdateVehicleYawOffset(uint32_t time);
    void CalcTargetCamera(CGObject_C* target, uint32_t time);
    void FaceTarget(CGObject_C* target, uint32_t time);
    void SyncFreeLookFacing();
    void UpdateFreeLookFacing(float x, float y, float* pitchOut);
    void SetTelescope(int32_t telescope);
    static int32_t UpdateCallback(const void* data, void* param);
    static int32_t CCommand_PitchLimit(const char* command, const char* arguments);
    static uint32_t GetCollisionQueryFlags();
    static float GetDefaultZoomMaxDistance();
    float GetDefaultZoomMinDistance();
    static void __stdcall AddShakeOffset(C3Vector& offset, float facing, float amplitude, float time, float frequency, CGCameraShakeType type, float damping, CGCameraDir dir);
    void SetPositionAndTargetWithRoll(const C3Vector& position, const C3Vector& target, float roll);
    void CommentatorSetViewAndPosition(const C3Vector& position, float facing, float pitch);
    void BarberShopSetView(float distance, float facing, float pitch);

    CM2Model* m_model;
    uint32_t m_someTime;
    HCAMERA m_modelCameraHandle;
    C34Matrix m_modelMatrix;
    uint32_t unused_0084;
    WOWGUID m_targetGUID;
    WOWGUID m_guid0090;
    uint32_t m_state; // STATE_FLAGS
    uint32_t m_flags; // FLAGS
    WOWGUID m_relativeTo;
    float m_terrainTilt;
    int32_t m_ignoreFacingRefs;
    int32_t m_groundTiltRefs;
    uint32_t m_viewIndex;
    CameraView m_views [MAX_CAMERA_VIEWS];
    float m_distance;
    float m_yaw;
    float m_pitch;
    float m_roll;
    float m_height;
    float m_yawOffset;
    float m_targetOffset;
    float m_groundTilt;
    float m_targetFov;
    float m_flyingMountHeight;
    private:
    C3Vector m_bobOffset;

    bool IsBobbing() const { return (this->m_state & STATE_FLAGS::STATE_BOBBING) != 0; }
    void BeginBobbingSmooth();

    public:
    float m_targetHeightNear;
    float m_targetHeightFar;
    float m_targetHeightSwim;
    float m_mountHeight;
    uint32_t m_heightChangedTimeMs;
    private:
    uint32_t m_motionFlags;
    uint32_t m_motionStartTime [NUM_CAMERA_MOTIONS];
    uint32_t m_motionStopTime [NUM_CAMERA_MOTIONS];
    uint32_t m_motionEndTime [NUM_CAMERA_MOTIONS];
    float m_motionSpeed [NUM_CAMERA_MOTIONS];

    public:
    C3Vector m_targetPosition;
    float unused_01D0;
    float m_targetFacing;
    uint32_t m_terrainTiltTime;
    float m_freeLookYaw;
    CAMERA_SMOOTH m_smoothDistance;
    CAMERA_SMOOTH m_smoothGroundTilt;
    CAMERA_SMOOTH m_smoothHeight;
    CAMERA_SMOOTH m_smoothPitch;
    CAMERA_SMOOTH m_smoothTargetOffset;
    CAMERA_SMOOTH m_smoothYaw;
    CAMERA_SMOOTH m_smoothFoV;
    private:
    uint32_t m_bobTime;
    float m_bobDuration;
    C3Vector m_bobStart;

    public:
    uint32_t unused_029C;
    int32_t m_underwater;
    uint32_t m_wasFlying;
    CAMERA_SMOOTH m_smoothFlyingHeight;
    float m_collideExtent;
    uint32_t m_vehicleZoomEnabled;
    CRange m_overrideDistanceRange;
    float m_vehicleExitZoomDistance;
    uint32_t m_vehicleYawStartTime;
    uint32_t m_vehicleYawEndTime;
    float m_vehicleYawFrom;
    float m_vehicleYawTo;
    float m_vehicleYawOffset;
    uint32_t m_vehiclePitchStartTime;
    uint32_t m_vehiclePitchEndTime;
    float m_vehiclePitchFrom;
    float m_vehiclePitchTo;
    float m_vehiclePitchOffset;
    uint32_t m_vehicleTrackingStyle;
    TSList<CameraShake> m_cameraShakeList;
    uint32_t m_prevViewIndex;
    float m_prevDistance;
    float m_preTelescopeDistance;
    float m_telescopePitchOffset;
    CVehicleCamera_C* m_vehicleCamera;

    float FOV() const override;
    C3Vector Forward() const override;
    C3Vector Right() const override;
    C3Vector Up() const override;

    CGCamera();
    ~CGCamera();
    void AddShake(const C3Vector& position, CGCameraShakeType type, CGCameraDir dir, float amplitude, float frequency, float duration, float timeOffset, float damping);
    void AddShakeById(int32_t shakeId, const C3Vector* position);
    void CalcTerrainTilt(CGObject_C* target, uint32_t time);
    void CameraTeleported(float facing);
    uint32_t CanSmoothTargetFacing(CGObject_C* target);
    void CancelSmoothPitch();
    void CancelSmoothTargetOffset();
    void CancelSmoothYaw();
    void ClampPitchAndNormalize();
    void ClampPitchToLimits(float delta);
    void ClearModelCamera();
    int32_t SetModelCamera(const char* fileName, const C3Vector* position, float facing, void (*callback)(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param), uint64_t param);
    void ClearVehicleExitZoomDistance();
    void CreateViewFromCamera(uint32_t view);
    void DecIgnoreFacing();
    void DisableFreeLook(BOOL keepSmoothing);
    void EnableFreeLook();
    C3Vector GetCameraPosition(const C3Vector& target, float distance, const C3Vector& offset);
    float GetChaseFacing(CGUnit_C* unit) const;
    C3Vector GetSafeWorldPos(CGObject_C* target) const;
    BOOL HasModelCamera();
    BOOL HasTargetOffset();
    void IncIgnoreFacing();
    void InitializeView();
    void RestoreSavedDistancePitch();
    uint32_t IsBobbingAllowed(CGObject_C* target);
    BOOL IsCustomViewSmoothingActive();
    BOOL IsFirstPersonView();
    BOOL IsViewDefault(uint32_t view);
    void LoadCameraSettings();
    void MakeRelativeTo(WOWGUID guid);
    void PickVehicleCamera();
    void OnVehicleCameraDestroyed();
    void ResetModelCamera();
    void RotateOffsetByRoll(C3Vector& offset);
    void SaveCameraSettings();
    void SaveViewToCVars(uint32_t view, float distance, float pitch, float yaw);
    int32_t SetDesiredFoVOffset(float offset, float delay, float scale, uint32_t time);
    int32_t SetDesiredGroundOffset(float offset, float delay, float scale, uint32_t time);
    int32_t SetDesiredTargetOffset(float offset, float delay, float scale, uint32_t time);
    void SetDesiredVehiclePitchOffset(float offset, uint32_t startTime, uint32_t endTime);
    void SetDesiredVehicleYawOffset(float offset, uint32_t startTime, uint32_t endTime);
    void SetTarget(CGObject_C* target, int32_t freeLook);
    void SetupWorldProjection(const CRect& projectionRect);
    void SetVehicleExitZoomDistance(float distance);
    void SetVehicleSeatZoomMaxDistance(float distance);
    void SetVehicleSeatZoomMaxDistanceToDefault();
    void SetVehicleSeatZoomMinDistance(float distance);
    void SetVehicleSeatZoomMinDistanceToDefault();
    void SetVehicleTrackingStyle(uint32_t style);
    void SetVehicleZoomEnabled(BOOL enabled, float duration, int32_t animate);
    BOOL ShouldSmoothPitch(float minPitch, float maxPitch);
    int32_t SmoothSetDistance(float distance, float delay, float scale, uint32_t time);
    int32_t SmoothSetFlyingMountHeight(float height, float delay, float scale, uint32_t time);
    int32_t SmoothSetHeight(float height, float delay, float scale, uint32_t time);
    float SmoothTargetFacing(float facing, int32_t moved);
    void StartMotion(CGCameraMotion move, uint32_t time, uint32_t duration, float speed);
    void StopMotion(CGCameraMotion move, uint32_t time) { // (inferred)
        STORM_ASSERT(move < NUM_CAMERA_MOTIONS);
        const uint32_t active = 1u << (2 * move);

        if (this->m_motionFlags & active) {
            this->m_motionStopTime[move] = time;
            this->m_motionFlags |= active << 1;
        }
    }
    int32_t StartSmoothDistance(float distance, float rate, uint32_t startTime);
    int32_t StartSmoothFlyingMountHeight(float height, float rate, uint32_t startTime);
    int32_t StartSmoothFoV(float offset, float rate, uint32_t startTime);
    int32_t StartSmoothGroundTilt(float offset, float rate, uint32_t startTime);
    int32_t StartSmoothHeight(float height, float rate, uint32_t startTime);
    int32_t StartSmoothPitch(float pitch, float rate, uint32_t startTime);
    int32_t StartSmoothTargetOffset(float offset, float rate, uint32_t startTime);
    int32_t StartSmoothYaw(float yaw, float rate, uint32_t startTime);
    void UpdateAutoInteractState(BOOL enabled);
    void UpdateBobbingState(int32_t moving);
    void SmoothFreeLook(CGInputControl* input, int32_t idle);
    void UpdateTrackingState(int32_t tracking);
    int32_t UpdateInebriation(float drunkness, BOOL immediate);
    float UpdateLiquidSurfaceStatus(CGObject_C* target);
    void UpdateMountHeightOrOffset(CGUnit_C* unit);
    void UpdateTargetFacing(CGObject_C* target, float& yaw, float& pitch, float& roll);
    void UpdateTargetHeight(CGObject_C* target, uint32_t time);
    void UpdateVehicleTarget(uint32_t time);
    void UpdateYaw(float delta);
    void ZoomIn(float distance, uint32_t time, float duration);
    void ZoomOut(float distance, uint32_t time, float duration);
    void ZoomToDistance(float distance, uint32_t time, float duration, int32_t lock);

    private:
    int32_t GetCameraDistance(float& distance, const C3Vector& position, const C3Vector& target, uint32_t flags);
    uint32_t CollideCameraWithWorld(const C3Vector& target, float& distance, float& height, const C3Vector& offset, float liquid, float& extent);
    void RunShakes(const C3Vector& position, C3Vector& offset);
    void UpdateMotion(uint32_t timestamp);
    void CalcModelCamera(uint32_t timestamp);
    int32_t FinishLoadingModel();
    void CheckUnderwater();
    int32_t FinishLoadingTarget(CGObject_C* target);
    C33Matrix ParentToWorld() const;
    void PerformTerrainTilt(CGObject_C* target, uint32_t time, BOOL immediate);
    int32_t SetDesiredPitchAngle(float pitch, float delay, float scale, uint32_t time);
    int32_t SetDesiredYawAngle(float yaw, float delay, float scale, uint32_t time);
    void SetModeFreeLook();
    void SetModeNormal();
};

extern float MAX_PITCH_ANGLE;
extern float MIN_PITCH_ANGLE;
extern int32_t s_cameraViewAngular[3];
extern const CAMERA_DEFAULTS s_cameraViewDefaults[CGCamera::MAX_CAMERA_VIEWS];
extern const float s_terrainTiltTable[10][2];
extern float s_targetHeightOffset;
extern float s_cameraBobFrequency;
extern float s_cameraBobVerticalAmplitude;
extern float s_cameraBobHorizontalAmplitude;

// Camera zoom distance bounds; ValidateCameraDistance rejects values outside them
// ("Value out of range (%f - %f)"). Names inferred.
constexpr float MIN_CAMERA_DIST = 0.0f;
constexpr float MAX_CAMERA_DIST = 50.0f;

// cameraSmoothStyle / cameraSmoothTrackingStyle values, from s_cameraSmoothStyleNames.
enum CAMERA_SMOOTH_STYLE : int32_t {
    CAMERA_SMOOTH_STYLE_NEVER = 0,
    CAMERA_SMOOTH_STYLE_SMART = 1,
    CAMERA_SMOOTH_STYLE_ALWAYS = 2,
    CAMERA_SMOOTH_STYLE_SPLINE = 3,
    CAMERA_SMOOTH_STYLE_SMARTER = 4,
    NUM_CAMERA_SMOOTH_STYLES,
};

// From s_cameraSmoothStateNames. SmoothFreeLook collects them as (1 << state) reason bits.
enum CAMERA_SMOOTH_STATE : int32_t {
    CAMERA_SMOOTH_STATE_IDLE = 0,
    CAMERA_SMOOTH_STATE_STOP = 1,
    CAMERA_SMOOTH_STATE_TRACK = 2,
    CAMERA_SMOOTH_STATE_MOVE = 3,
    CAMERA_SMOOTH_STATE_STRAFE = 4,
    CAMERA_SMOOTH_STATE_TURN = 5,
    CAMERA_SMOOTH_STATE_FEAR = 6,
    NUM_CAMERA_SMOOTH_STATES,
};

#define CAMERA_SMOOTH_STATE_BIT(state) (1u << (state))
#define CAMERA_SMOOTH_STATE_ALL_BITS (CAMERA_SMOOTH_STATE_BIT(NUM_CAMERA_SMOOTH_STATES) - 1)

// From s_cameraSmoothParamNames.
enum CAMERA_SMOOTH_PARAM : int32_t {
    CAMERA_SMOOTH_PARAM_DELAY = 0,
    CAMERA_SMOOTH_PARAM_FACTOR = 1,
    NUM_CAMERA_SMOOTH_PARAMS,
};

// From s_cameraViewDataNames.
enum CAMERA_VIEW_DATA : int32_t {
    CAMERA_VIEW_DATA_DISTANCE = 0,
    CAMERA_VIEW_DATA_PITCH = 1,
    CAMERA_VIEW_DATA_YAW = 2,
    NUM_CAMERA_VIEW_DATA,
};

// From s_cameraTerrainTiltStateNames.
enum CAMERA_TERRAIN_TILT_STATE : int32_t {
    CAMERA_TERRAIN_TILT_STATE_FALL = 0,
    CAMERA_TERRAIN_TILT_STATE_FEAR = 1,
    CAMERA_TERRAIN_TILT_STATE_IDLE = 2,
    CAMERA_TERRAIN_TILT_STATE_JUMP = 3,
    CAMERA_TERRAIN_TILT_STATE_MOVE = 4,
    CAMERA_TERRAIN_TILT_STATE_STRAFE = 5,
    CAMERA_TERRAIN_TILT_STATE_SWIM = 6,
    CAMERA_TERRAIN_TILT_STATE_TAXI = 7,
    CAMERA_TERRAIN_TILT_STATE_TRACK = 8,
    CAMERA_TERRAIN_TILT_STATE_TURN = 9,
    NUM_CAMERA_TERRAIN_TILT_STATES,
};

// From s_cameraTerrainTiltParamNames.
enum CAMERA_TERRAIN_TILT_PARAM : int32_t {
    CAMERA_TERRAIN_TILT_PARAM_ABSORB = 0,
    CAMERA_TERRAIN_TILT_PARAM_DELAY = 1,
    CAMERA_TERRAIN_TILT_PARAM_FACTOR = 2,
    NUM_CAMERA_TERRAIN_TILT_PARAMS,
};

extern CVar* s_cvCameraView;
extern CVar* s_cvCameraViewData[CGCamera::MAX_CAMERA_VIEWS][NUM_CAMERA_VIEW_DATA];
extern CVar* s_cameraSmooth;
extern CVar* s_cvCameraSmoothStyle;
extern CVar* s_cvCameraTerrainTilt;
extern CVar* s_cvCameraTerrainTiltState[NUM_CAMERA_SMOOTH_STYLES][NUM_CAMERA_TERRAIN_TILT_STATES][NUM_CAMERA_TERRAIN_TILT_PARAMS];
extern CVar* s_cvCameraTerrainTiltTimeMin;
extern CVar* s_cvCameraTerrainTiltTimeMax;
extern CVar* s_cvCameraGroundSmoothSpeed;
extern CVar* s_cvCameraFoVSmoothSpeed;
extern CVar* s_cvCameraHeightSmoothSpeed;
extern CVar* s_cvCameraFlyingMountHeightSmoothSpeed;
extern CVar* s_cvCameraHeightIgnoreStandState;
extern CVar* s_cvCameraSavedDistance;
extern CVar* s_cvCameraSavedVehicleDistance;
extern CVar* s_cvCameraSavedPitch;
extern CVar* s_cvCameraPivot;
extern CVar* s_cvCameraSmoothPitch;
extern CVar* s_cvCameraBobbing;
extern CVar* s_cvCameraBobbingSmoothSpeed;
extern CVar* s_cvCameraCustomViewSmoothing;
extern CVar* s_cvCameraDistanceMoveSpeed;
extern CVar* s_cvCameraDistanceSmoothSpeed;
extern CVar* s_cvCameraPitchSmoothSpeed;
extern CVar* s_cvCameraTargetSmoothSpeed;
extern CVar* s_cvCameraYawSmoothSpeed;
extern CVar* s_cameraWaterCollision;
extern CVar* s_cvCameraSmoothTimeMax;
extern CVar* s_cvCameraSmoothTimeMin;
extern CVar* s_cvCameraYawSmoothMax;
extern CVar* s_cvCameraYawSmoothMin;
extern CVar* s_cvCameraPitchSmoothMax;
extern CVar* s_cvCameraPitchSmoothMin;
extern CVar* s_cvCameraDistanceMaxFactor;
extern CVar* s_cvCameraDistanceMax;
extern CVar* s_cvCameraSubmergeFinalPitch;
extern CVar* s_cvCameraSurfaceFinalPitch;
extern CVar* s_cvCameraSubmergePitch;
extern CVar* s_cvCameraSurfacePitch;
extern CVar* s_cvCameraDive;
extern CVar* s_cvCameraPivotDYMin;
extern CVar* s_cvCameraPivotDXMax;
extern CVar* s_cvCameraSmoothViewData[NUM_CAMERA_SMOOTH_STYLES][NUM_CAMERA_VIEW_DATA][NUM_CAMERA_SMOOTH_PARAMS];
extern CVar* s_cvCameraSmoothState[NUM_CAMERA_SMOOTH_STYLES][NUM_CAMERA_SMOOTH_STATES][NUM_CAMERA_SMOOTH_PARAMS];
extern CVar* s_cvCameraSmoothYaw;
extern CVar* s_cvCameraSmoothTrackingStyle;
extern CVar* s_cvCameraViewBlendStyle;
extern CVar* s_cvCameraYawMoveSpeed;
extern CVar* s_cvCameraPitchMoveSpeed;
extern CVar* s_cvMouseInvertPitch;
extern CVar* s_cvMouseInvertYaw;

void CameraRegisterCVars();

void CameraRegisterScriptFunctions();
void CameraUnregisterScriptFunctions();

float CameraEaseInOut(float t);

#endif
