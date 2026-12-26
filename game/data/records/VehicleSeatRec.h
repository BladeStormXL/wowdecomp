#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Imported verbatim from VehicleSeat.dbc; keep signed 32-bit record storage.
// Names describe 3.3.5 client behavior checked against the supplied 720-row CSV.
// UNUSED: no observed client use or set rows; UNKNOWN: meaning remains unresolved.
enum VEHICLE_SEAT_FLAGS : int32_t {
    VEHICLE_SEAT_FLAG_NONE                                         = 0x00000000,
    VEHICLE_SEAT_FLAG_HAS_LOWER_ANIM_FOR_ENTER                     = 0x00000001,
    VEHICLE_SEAT_FLAG_HAS_LOWER_ANIM_FOR_RIDE                      = 0x00000002,
    VEHICLE_SEAT_FLAG_HAS_UPPER_ANIM_FOR_RIDE                      = 0x00000004,
    // Exit mode follows MOVEFLAG2_VEHICLE_EXIT_VOLUNTARY (0x40).
    // A cleared movement bit selects the forced-exit animation.
    VEHICLE_SEAT_FLAG_USE_EXIT_ANIM_ON_VOLUNTARY_EXIT              = 0x00000008,
    VEHICLE_SEAT_FLAG_UNKNOWN_4                                    = 0x00000010,
    VEHICLE_SEAT_FLAG_ENTER_EASE_IN                                = 0x00000020,
    VEHICLE_SEAT_FLAG_ENTER_EASE_OUT                               = 0x00000040,
    VEHICLE_SEAT_FLAG_EXIT_EASE_IN                                 = 0x00000080,
    VEHICLE_SEAT_FLAG_EXIT_EASE_OUT                                = 0x00000100,
    VEHICLE_SEAT_FLAG_HIDE_PASSENGER                               = 0x00000200,
    VEHICLE_SEAT_FLAG_ALLOW_TURNING                                = 0x00000400,
    VEHICLE_SEAT_FLAG_CAN_CONTROL                                  = 0x00000800,
    VEHICLE_SEAT_FLAG_CAN_CAST_MOUNT_SPELL                         = 0x00001000,
    VEHICLE_SEAT_FLAG_CAN_CAST_SHAPESHIFT_SPELL                    = 0x00002000,
    VEHICLE_SEAT_FLAG_CAN_ATTACK                                   = 0x00004000,
    VEHICLE_SEAT_FLAG_USE_EXIT_ANIM_ON_FORCED_EXIT                 = 0x00008000,
    VEHICLE_SEAT_FLAG_UNKNOWN_16                                   = 0x00010000,
    VEHICLE_SEAT_FLAG_HAS_VEHICLE_RIDE_ANIM                        = 0x00020000,
    VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_VOLUNTARY_EXIT      = 0x00040000,
    VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_FORCED_EXIT         = 0x00080000,
    VEHICLE_SEAT_FLAG_PASSENGER_NOT_SELECTABLE                     = 0x00100000,
    VEHICLE_SEAT_FLAG_FORCE_EXIT_END_ANIM                          = 0x00200000,
    VEHICLE_SEAT_FLAG_HAS_VEHICLE_ENTER_ANIM                       = 0x00400000,
    VEHICLE_SEAT_FLAG_IS_USING_VEHICLE_CONTROLS                    = 0x00800000,
    VEHICLE_SEAT_FLAG_ENABLE_VEHICLE_ZOOM                          = 0x01000000,
    VEHICLE_SEAT_FLAG_CAN_EXIT                                     = 0x02000000,
    VEHICLE_SEAT_FLAG_CAN_SWITCH                                   = 0x04000000,
    VEHICLE_SEAT_FLAG_TRANSITION_ANIM_ENTER_TIMER                  = 0x08000000,
    VEHICLE_SEAT_FLAG_TRANSITION_ANIM_EXIT_TIMER                   = 0x10000000,
    VEHICLE_SEAT_FLAG_HAS_VEHICLE_UI                               = 0x20000000,
    VEHICLE_SEAT_FLAG_UNKNOWN_30                                   = 0x40000000,
    VEHICLE_SEAT_FLAG_ALLOWS_INTERACTION                           = (-2147483647 - 1),

    VEHICLE_SEAT_FLAG_CONTROLLED_SUMMON_RESTRICTION_MASK = VEHICLE_SEAT_FLAG_CAN_CONTROL
        | VEHICLE_SEAT_FLAG_UNKNOWN_30,
};

enum VEHICLE_SEAT_FLAGS_B : int32_t {
    VEHICLE_SEAT_FLAG_B_NONE                                       = 0x00000000,
    VEHICLE_SEAT_FLAG_B_CAMERA_INTERPOLATE_POSITION                = 0x00000001,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_1                                  = 0x00000002,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_2                                  = 0x00000004,
    VEHICLE_SEAT_FLAG_B_TARGETS_IN_RAID_UI                         = 0x00000008,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_4                                  = 0x00000010,
    VEHICLE_SEAT_FLAG_B_EJECTABLE                                  = 0x00000020,
    VEHICLE_SEAT_FLAG_B_CAMERA_ENTER_TIMING                        = 0x00000040,
    VEHICLE_SEAT_FLAG_B_CAMERA_EXIT_TIMING                         = 0x00000080,
    VEHICLE_SEAT_FLAG_B_CAMERA_USE_MODEL_POSITION                  = 0x00000100,
    VEHICLE_SEAT_FLAG_B_CAMERA_USE_VEHICLE_POSITION                = 0x00000200,
    VEHICLE_SEAT_FLAG_B_CAMERA_USE_SEAT_ZOOM                       = 0x00000400,
    VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ENTER_ZOOM                      = 0x00000800,
    VEHICLE_SEAT_FLAG_B_CAMERA_SKIP_ZOOM_OUT                       = 0x00001000,
    VEHICLE_SEAT_FLAG_B_CAMERA_SKIP_ZOOM_IN                        = 0x00002000,
    VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ZOOM_MIN                        = 0x00004000,
    VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ZOOM_MAX                        = 0x00008000,
    VEHICLE_SEAT_FLAG_B_MIRROR_VEHICLE_ANIMS                       = 0x00010000,
    VEHICLE_SEAT_FLAG_B_CAMERA_ENTER_CHASE                         = 0x00020000,
    VEHICLE_SEAT_FLAG_B_CAMERA_EXIT_CHASE                          = 0x00040000,
    VEHICLE_SEAT_FLAG_B_CAMERA_INTERPOLATE_FACING                  = 0x00080000,
    VEHICLE_SEAT_FLAG_B_EXIT_ON_CAST                               = 0x00100000,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_21                                 = 0x00200000,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_22                                 = 0x00400000,
    VEHICLE_SEAT_FLAG_B_FORCE_ENTER_ANIM_FACING                    = 0x00800000,
    VEHICLE_SEAT_FLAG_B_ALLOW_PASSENGER_TRANSITION                 = 0x01000000,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_25                                 = 0x02000000,
    VEHICLE_SEAT_FLAG_B_UNUSED_26                                  = 0x04000000,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_27                                 = 0x08000000,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_28                                 = 0x10000000,
    VEHICLE_SEAT_FLAG_B_UNUSED_29                                  = 0x20000000,
    VEHICLE_SEAT_FLAG_B_UNKNOWN_30                                 = 0x40000000,
    VEHICLE_SEAT_FLAG_B_UNUSED_31                                  = (-2147483647 - 1),

    VEHICLE_SEAT_FLAG_B_CAMERA_FACING_INTERPOLATION_MASK = VEHICLE_SEAT_FLAG_B_CAMERA_INTERPOLATE_POSITION
        | VEHICLE_SEAT_FLAG_B_CAMERA_INTERPOLATE_FACING,
};

class VehicleSeatRec {
    public:
    int32_t m_id;
    int32_t m_flags; // VEHICLE_SEAT_FLAGS
    int32_t m_attachmentID;
    float m_attachmentOffset [3];
    float m_enterPreDelay; // STATE_ENTER_DELAY length
    float m_enterSpeed;
    float m_enterGravity;
    float m_enterMinDuration;
    float m_enterMaxDuration;
    float m_enterMinArcHeight;
    float m_enterMaxArcHeight;
    int32_t m_enterAnimStart;
    int32_t m_enterAnimLoop;
    int32_t m_rideAnimStart;
    int32_t m_rideAnimLoop;
    int32_t m_rideUpperAnimStart;
    int32_t m_rideUpperAnimLoop;
    float m_exitPreDelay; // STATE_EXIT_DELAY length
    float m_exitSpeed;
    float m_exitGravity;
    float m_exitMinDuration;
    float m_exitMaxDuration;
    float m_exitMinArcHeight;
    float m_exitMaxArcHeight;
    int32_t m_exitAnimStart;
    int32_t m_exitAnimLoop;
    int32_t m_exitAnimEnd;
    float m_passengerYaw; // subtracted from the facing before RotateAroundZ
    float m_passengerPitch;
    float m_passengerRoll; // RotateAroundX
    int32_t m_passengerAttachmentID;
    int32_t m_vehicleEnterAnim;
    int32_t m_vehicleExitAnim;
    int32_t m_vehicleRideAnimLoop;
    int32_t m_field33512213034;
    int32_t m_vehicleExitAnimBone;
    int32_t m_vehicleEnterAnimBone;
    float m_enterTransitionAnimTimeout; // seconds, with VEHICLE_SEAT_FLAG_TRANSITION_ANIM_ENTER_TIMER
    float m_exitTransitionAnimTimeout; // seconds, with VEHICLE_SEAT_FLAG_TRANSITION_ANIM_EXIT_TIMER
    int32_t m_vehicleAbilityDisplay;
    int32_t m_enterUisoundID;
    int32_t m_exitUisoundID; // sound passed with UNIT_EXITED_VEHICLE
    int32_t m_uiSkin;
    int32_t m_flagsB; // VEHICLE_SEAT_FLAGS_B
    float m_cameraEnterDelay; // with VEHICLE_SEAT_FLAG_B_CAMERA_ENTER_TIMING
    float m_cameraEnterDuration; // with VEHICLE_SEAT_FLAG_B_CAMERA_ENTER_TIMING
    float m_cameraExitDelay; // with VEHICLE_SEAT_FLAG_B_CAMERA_EXIT_TIMING
    float m_cameraExitDuration; // with VEHICLE_SEAT_FLAG_B_CAMERA_EXIT_TIMING
    float m_field33512213048;
    float m_field33512213049;
    float m_field33512213050;
    float m_cameraPosChaseRate; // position chaser time is 20 / rate
    float m_cameraFacingChaseRate; // facing chaser time is 20 / rate
    float m_cameraEnteringZoom; // with VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ENTER_ZOOM
    float m_cameraSeatZoomMin; // with VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ZOOM_MIN
    float m_cameraSeatZoomMax; // with VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ZOOM_MAX

    static constexpr const char* STOCK_FILE = "DBFilesClient\\VehicleSeat.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&VehicleSeatRec::m_id),
            &VehicleSeatRec::m_flags,
            &VehicleSeatRec::m_attachmentID,
            &VehicleSeatRec::m_attachmentOffset,
            &VehicleSeatRec::m_enterPreDelay,
            &VehicleSeatRec::m_enterSpeed,
            &VehicleSeatRec::m_enterGravity,
            &VehicleSeatRec::m_enterMinDuration,
            &VehicleSeatRec::m_enterMaxDuration,
            &VehicleSeatRec::m_enterMinArcHeight,
            &VehicleSeatRec::m_enterMaxArcHeight,
            &VehicleSeatRec::m_enterAnimStart,
            &VehicleSeatRec::m_enterAnimLoop,
            &VehicleSeatRec::m_rideAnimStart,
            &VehicleSeatRec::m_rideAnimLoop,
            &VehicleSeatRec::m_rideUpperAnimStart,
            &VehicleSeatRec::m_rideUpperAnimLoop,
            &VehicleSeatRec::m_exitPreDelay,
            &VehicleSeatRec::m_exitSpeed,
            &VehicleSeatRec::m_exitGravity,
            &VehicleSeatRec::m_exitMinDuration,
            &VehicleSeatRec::m_exitMaxDuration,
            &VehicleSeatRec::m_exitMinArcHeight,
            &VehicleSeatRec::m_exitMaxArcHeight,
            &VehicleSeatRec::m_exitAnimStart,
            &VehicleSeatRec::m_exitAnimLoop,
            &VehicleSeatRec::m_exitAnimEnd,
            &VehicleSeatRec::m_passengerYaw,
            &VehicleSeatRec::m_passengerPitch,
            &VehicleSeatRec::m_passengerRoll,
            &VehicleSeatRec::m_passengerAttachmentID,
            &VehicleSeatRec::m_vehicleEnterAnim,
            &VehicleSeatRec::m_vehicleExitAnim,
            &VehicleSeatRec::m_vehicleRideAnimLoop,
            &VehicleSeatRec::m_field33512213034,
            &VehicleSeatRec::m_vehicleExitAnimBone,
            &VehicleSeatRec::m_vehicleEnterAnimBone,
            &VehicleSeatRec::m_enterTransitionAnimTimeout,
            &VehicleSeatRec::m_exitTransitionAnimTimeout,
            &VehicleSeatRec::m_vehicleAbilityDisplay,
            &VehicleSeatRec::m_enterUisoundID,
            &VehicleSeatRec::m_exitUisoundID,
            &VehicleSeatRec::m_uiSkin,
            &VehicleSeatRec::m_flagsB,
            &VehicleSeatRec::m_cameraEnterDelay,
            &VehicleSeatRec::m_cameraEnterDuration,
            &VehicleSeatRec::m_cameraExitDelay,
            &VehicleSeatRec::m_cameraExitDuration,
            &VehicleSeatRec::m_field33512213048,
            &VehicleSeatRec::m_field33512213049,
            &VehicleSeatRec::m_field33512213050,
            &VehicleSeatRec::m_cameraPosChaseRate,
            &VehicleSeatRec::m_cameraFacingChaseRate,
            &VehicleSeatRec::m_cameraEnteringZoom,
            &VehicleSeatRec::m_cameraSeatZoomMin,
            &VehicleSeatRec::m_cameraSeatZoomMax);
    }
};
