#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Power displays of a Vehicle.dbc record.
constexpr int32_t NUM_VEHICLE_POWER_DISPLAYS = 3;

// Seat columns per Vehicle.dbc record.
static const uint32_t MAX_VEHICLE_SEATS = 8;

// Vehicle.dbc m_uiLocomotionType, named after GetBattlefieldVehicleInfo's s_vehicleTypes strings.
enum VEHICLE_UI_LOCOMOTION_TYPE : int32_t {
    VEHICLE_UI_LOCOMOTION_DRIVE = 0, // "Drive"
    VEHICLE_UI_LOCOMOTION_FLY = 1, // "Fly"
    VEHICLE_UI_LOCOMOTION_IDLE = 2, // "Idle"
    VEHICLE_UI_LOCOMOTION_AIRSHIP_HORDE = 3, // "Airship Horde"
    VEHICLE_UI_LOCOMOTION_AIRSHIP_ALLIANCE = 4, // "Airship Alliance"
    NUM_VEHICLE_UI_LOCOMOTION_TYPES = 5,
};

class VehicleRec {
    public:
    // DBC flags; distinct from CVehicle_C runtime state and VehicleSeatRec flags.
    enum FLAGS : int32_t {
        USE_UNIT_PITCH = 0x10,
        USE_PITCH_LIMITS = 0x40,
        UNSTOPPABLE_GROUND = 0x80,
        UNSTOPPABLE_SWIMMING_OR_FLYING = 0x100,
        USE_PITCH_BONE = 0x200,
        ADJUSTABLE_AIM_ANGLE = 0x400,
        ADJUSTABLE_AIM_POWER = 0x800,
        FIXED_FACING = 0x1000,
        HIGH_PRIORITY_CASTING_ANIMATION = 0x10000,
        ALLOW_CAMERA_PITCH_INPUT = 0x40000,
        CUSTOM_CAMERA_FADE_DISTANCE = 0x80000,
        CUSTOM_POWER_DISPLAY = 0x100000,
        LIMIT_FACING = 0x200000,
        TRAJECTORY_ALWAYS = 0x800000,
        TRAJECTORY_MOUSE_DRAG = 0x1000000,
        TRAJECTORY_PITCH_INPUT = 0x2000000,
        TRAJECTORY_FREE_LOOK = 0x4000000,
        TRAJECTORY_CAST_MISSILE = 0x8000000,
        BATTLEFIELD_VEHICLE = 0x10000000,
        PREVENT_ATTACKS_WITH_PASSENGERS = 0x20000000, // Blocks attacks both ways with passengers, including nested passengers, when either unit has UNIT_FLAG2_RESTRICT_VEHICLE_ATTACKS.
        UNKNOWN_40000000 = 0x40000000,
        TRAJECTORY_MASK = 0xF800000,
        MOUSE_AIM_CAMERA_PITCH_MASK = 0x40040000,
    };

    int32_t m_id;
    int32_t m_flags;
    float m_turnSpeed;
    float m_pitchSpeed;
    float m_pitchMin;
    float m_pitchMax;
    int32_t m_seatID [MAX_VEHICLE_SEATS];
    float m_mouseLookOffsetPitch;
    float m_cameraFadeDistScalarMin;
    float m_cameraFadeDistScalarMax;
    float m_cameraPitchOffset;
    float m_facingLimitRight;
    float m_facingLimitLeft;
    float m_msslTrgtTurnLingering;
    float m_msslTrgtPitchLingering;
    float m_msslTrgtMouseLingering;
    float m_msslTrgtEndOpacity;
    float m_msslTrgtArcSpeed;
    float m_msslTrgtArcRepeat;
    float m_msslTrgtArcWidth;
    float m_msslTrgtImpactRadius [2];
    const char* m_msslTrgtArcTexture;
    const char* m_msslTrgtImpactTexture;
    const char* m_msslTrgtImpactModel [2];
    float m_cameraYawOffset;
    int32_t m_uiLocomotionType; // VEHICLE_UI_LOCOMOTION_TYPE
    float m_msslTrgtImpactTexRadius;
    int32_t m_vehicleUiindicatorID;
    int32_t m_powerDisplayID [NUM_VEHICLE_POWER_DISPLAYS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Vehicle.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&VehicleRec::m_id),
            &VehicleRec::m_flags,
            &VehicleRec::m_turnSpeed,
            &VehicleRec::m_pitchSpeed,
            &VehicleRec::m_pitchMin,
            &VehicleRec::m_pitchMax,
            &VehicleRec::m_seatID,
            &VehicleRec::m_mouseLookOffsetPitch,
            &VehicleRec::m_cameraFadeDistScalarMin,
            &VehicleRec::m_cameraFadeDistScalarMax,
            &VehicleRec::m_cameraPitchOffset,
            &VehicleRec::m_facingLimitRight,
            &VehicleRec::m_facingLimitLeft,
            &VehicleRec::m_msslTrgtTurnLingering,
            &VehicleRec::m_msslTrgtPitchLingering,
            &VehicleRec::m_msslTrgtMouseLingering,
            &VehicleRec::m_msslTrgtEndOpacity,
            &VehicleRec::m_msslTrgtArcSpeed,
            &VehicleRec::m_msslTrgtArcRepeat,
            &VehicleRec::m_msslTrgtArcWidth,
            &VehicleRec::m_msslTrgtImpactRadius,
            &VehicleRec::m_msslTrgtArcTexture,
            &VehicleRec::m_msslTrgtImpactTexture,
            &VehicleRec::m_msslTrgtImpactModel,
            &VehicleRec::m_cameraYawOffset,
            &VehicleRec::m_uiLocomotionType,
            &VehicleRec::m_msslTrgtImpactTexRadius,
            &VehicleRec::m_vehicleUiindicatorID,
            &VehicleRec::m_powerDisplayID);
    }
};
