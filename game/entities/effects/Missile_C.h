#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_MISSILE_C_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_MISSILE_C_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/spells/Spell_C.h"
#include "game/sound/SoundInterface2.h"

// Minimum follow-ground parameters used when constructing native missiles.
constexpr float MISSILE_MIN_HEIGHT = 0.25f;
constexpr float MISSILE_MIN_GROUND_DROP_SPEED = 0.01f;

class C44Matrix;
class CGObject_C;
class CGUnit_C;
struct CMapEntity;
class CMissileCollision;
class CM2Model;
struct SimpleScriptIO;

struct MissileCollisionData {
    WOWGUID m_casterGuid;
    uint8_t m_castID;
    uint8_t unknown_0009[3];
    C3Vector m_position;
};

struct ChaserState {
    C3Vector m_position;
    C3Vector m_velocity;

    ChaserState() = default;
    ChaserState(const C3Vector& position, const C3Vector& velocity);
    void ChaserImplementation(const C3Vector& target, float stiffness, float elapsed);
};

// Client runtime state for CMissile::m_flags, reconstructed from 3.3.5 logic.
// These masks are separate from the DBC flags in SpellMissileRec::m_flags.
enum MISSILE_FLAGS : uint32_t {
    MISSILE_FLAG_NONE                                 = 0x00000000u,
    // Successful hit for a flight using scalar hit/miss results.
    MISSILE_FLAG_HIT                                  = 0x00000001u,
    MISSILE_FLAG_ATTACHED_TO_VICTIM                   = 0x00000002u,
    // Ranged ammunition that can remain attached after a hit.
    MISSILE_FLAG_ATTACH_ON_HIT                        = 0x00000004u,
    // Miss/dodge/evade or a deflected missile flying past its target.
    MISSILE_FLAG_MISS_FLY_BY                          = 0x00000008u,
    MISSILE_FLAG_MISS_BLOCK                           = 0x00000010u,
    // Resist/immune feedback, including temporary immunity.
    MISSILE_FLAG_MISS_RESIST                          = 0x00000020u,
    // Deflect away from the target; parries are converted to MISS_DEFLECTED.
    MISSILE_FLAG_MISS_DEFLECT                         = 0x00000040u,
    MISSILE_FLAG_MISS_REFLECT                         = 0x00000080u,
    MISSILE_FLAG_MISS_FEEDBACK_REPORTED               = 0x00000100u,
    // Use the target/result arrays and advance through successive targets.
    MISSILE_FLAG_BOUNCING                             = 0x00000200u,
    // Reflected leg targets the original caster and uses scalar hit results.
    MISSILE_FLAG_REFLECTED                            = 0x00000400u,
    MISSILE_FLAG_ORIENT_TO_MOVEMENT                   = 0x00000800u,
    MISSILE_FLAG_UPDATE_PROGRESS                      = 0x00001000u,
    MISSILE_FLAG_MOVE_LAUNCH_WITH_TRANSPORT           = 0x00002000u,
    MISSILE_FLAG_FOLLOW_GROUND                        = 0x00004000u,
    // Use the model position for impact FX after motion-script translation.
    MISSILE_FLAG_USE_MODEL_IMPACT_POSITION            = 0x00008000u,
    MISSILE_FLAG_BALLISTIC_TRAJECTORY                 = 0x00010000u,
    // Flight without a target GUID; eligible for duration-based interpolation.
    MISSILE_FLAG_FIXED_DESTINATION                    = 0x00020000u,
    MISSILE_FLAG_TRAJECTORY_DURATION_ADJUSTED         = 0x00040000u,
    // Trajectory-specific particle emitter setup has run.
    MISSILE_FLAG_TRAJECTORY_PARTICLES_INITIALIZED     = 0x00080000u,
    MISSILE_FLAG_HAS_SMOOTH_DIRECTION                 = 0x00100000u,
    // Enable collision detection for a locally controlled caster or its pet.
    MISSILE_FLAG_LOCAL_COLLISION_DETECTION            = 0x00200000u,
    // A remote trajectory collision position has been recorded.
    MISSILE_FLAG_HAS_REMOTE_COLLISION                 = 0x00400000u,
    // At least one model-FX wait pass has run.
    MISSILE_FLAG_MODEL_FX_WAIT_STARTED                = 0x00800000u,
    MISSILE_FLAG_MOTION_SCRIPT_OVERRIDES_SPEED        = 0x01000000u,
    // Preserve the precast model's animated transform for the first flight update.
    MISSILE_FLAG_USE_ANIMATED_MODEL_TRANSFORM         = 0x02000000u,
    MISSILE_FLAG_TRANSPORT_OFFSET_INITIALIZED         = 0x04000000u,
    // SPELL_ATTR7_REFLECTION_ONLY_DEFENDS turns reflection into deflection.
    MISSILE_FLAG_REFLECT_AS_DEFLECT                   = 0x08000000u,
    // Delay emitter/ribbon shutdown until the next model-FX wait pass.
    MISSILE_FLAG_DEFER_MODEL_FX_SHUTDOWN              = 0x10000000u,
    // Bits 29-31 have no observed consumers or setters in this client.
    MISSILE_FLAG_UNKNOWN_29                           = 0x20000000u,
    MISSILE_FLAG_UNKNOWN_30                           = 0x40000000u,
    MISSILE_FLAG_UNKNOWN_31                           = 0x80000000u,

    MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK = MISSILE_FLAG_ORIENT_TO_MOVEMENT
        | MISSILE_FLAG_UPDATE_PROGRESS
        | MISSILE_FLAG_MOVE_LAUNCH_WITH_TRANSPORT,
    MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK = MISSILE_FLAG_ORIENT_TO_MOVEMENT
        | MISSILE_FLAG_UPDATE_PROGRESS
        | MISSILE_FLAG_MOVE_LAUNCH_WITH_TRANSPORT
        | MISSILE_FLAG_FOLLOW_GROUND,
    MISSILE_FLAG_TRAJECTORY_SETUP_MASK = MISSILE_FLAG_ORIENT_TO_MOVEMENT
        | MISSILE_FLAG_BALLISTIC_TRAJECTORY,
    MISSILE_FLAG_DESTINATION_TIMING_MASK = MISSILE_FLAG_FOLLOW_GROUND
        | MISSILE_FLAG_FIXED_DESTINATION
        | MISSILE_FLAG_MOTION_SCRIPT_OVERRIDES_SPEED,
    MISSILE_FLAG_BOUNCE_RESET_MASK = MISSILE_FLAG_HIT
        | MISSILE_FLAG_ATTACHED_TO_VICTIM
        | MISSILE_FLAG_MISS_FLY_BY
        | MISSILE_FLAG_MISS_BLOCK
        | MISSILE_FLAG_MISS_RESIST
        | MISSILE_FLAG_MISS_DEFLECT
        | MISSILE_FLAG_MISS_REFLECT
        | MISSILE_FLAG_MISS_FEEDBACK_REPORTED
        | MISSILE_FLAG_REFLECTED
        | MISSILE_FLAG_REFLECT_AS_DEFLECT,
    MISSILE_FLAG_REFLECTION_RESET_MASK = MISSILE_FLAG_MISS_REFLECT
        | MISSILE_FLAG_MISS_FEEDBACK_REPORTED
        | MISSILE_FLAG_REFLECTED,
};

class CMissile {
    public:
    static void UpdateStaticLists();
    static void RemoveMissiles();
    static CMissile* s_inFlightMissileList;
    static CMissile* s_missileDestroyList;
    static CMissile* NewMissile();
    static CMissile* CopyMissile(const CMissile* source);
    static void ClearInFlightMissilesWithTarget(WOWGUID target);
    static uint32_t* s_missileHeap;

    static void AdjustAllMissileTrajectoryDurations(uint8_t castID, uint32_t duration);
    static void Destroy();
    static void Initialize();
    static void OnRemoteMissileTrajectoryCollision(const MissileCollisionData& data);
    static void ScriptManagerCallback(uint32_t event);
    static void StartFizzling(WOWGUID caster, uint8_t castID, uint32_t spellID);
    static void UpdateAttachments(WOWGUID guid);

    WOWGUID m_caster;
    WOWGUID m_targetGuid;
    WOWGUID m_transportGuid;
    CM2Model* m_model;
    uint32_t m_spellID;
    uint8_t m_castID;
    uint8_t unknown_0021[3];
    float m_speed;
    float m_baseSpeed;
    C3Vector m_position;
    C3Vector m_launchPos;
    C3Vector m_impactPos;
    C3Vector m_worldImpactPos;
    C3Vector m_lastModelPos;
    uint32_t m_flags; // MISSILE_FLAGS
    int32_t m_attachmentID;
    C3Vector m_attachOffset;
    int32_t m_soundKitID;
    SI2SoundHandle m_missileSound;
    MISS_REASON m_hitResult;
    MISS_REASON m_missReason;
    uint32_t m_destroyTime;
    TSGrowableArray<uint64_t> m_targets;
    TSGrowableArray<SpellCastTargetPoint> m_targetPoints;
    TSGrowableArray<MISS_REASON> m_targetHitResults;
    TSGrowableArray<MISS_REASON> m_targetMissReasons;
    uint32_t m_victimAnimTime;
    uint32_t m_castTime;
    uint32_t m_duration;
    uint32_t m_lastUpdateTime;
    uint32_t m_currentTarget;
    float m_scale;
    float m_progress;
    float m_horizontalProgress;
    float m_groundOffset;
    float m_followGroundRate;
    float m_followGroundStart;
    uint32_t m_motionFlags;
    int32_t m_missileIndex;
    int32_t m_missileCount;
    float m_pitch;
    float m_trajectorySpeed;
    C3Vector m_velocity;
    float m_travelTime;
    float m_timeScale;
    uint32_t m_arrivalTime;
    uint32_t m_adjustTime;
    uint32_t m_adjustedDuration;
    float m_gravity;
    uint32_t m_fizzleTime;
    CMissileCollision* m_missileCollision;
    C3Vector m_remoteCollisionPos;
    CMapEntity* m_mapEntity;
    CMapEntity* m_mapEntity2;
    CMissile** m_prevLink;
    CMissile* m_next;
    uint32_t m_memHandle;
    uint32_t unknown_016C;
    WOWGUID m_targetingUnit;
    uint32_t m_targetingEffectTime;
    int32_t m_motionScriptFunction;
    uint32_t m_fireTime;
    float m_initialDistance;
    float m_random[3];
    C3Vector m_smoothDirection;
    C3Vector m_lastTransportPos;
    ChaserState m_transportOffset;
    uint32_t unknown_01C4;

    void AdjustTrajectoryDuration(uint32_t duration);
    void ApplyMotionScriptFunctionRotationAndScale(const SimpleScriptIO& io, C44Matrix& matrix);
    int32_t ApplyMotionScriptFunctionTranslation(const SimpleScriptIO& io, C44Matrix& matrix);
    int32_t CallMotionScriptFunction(SimpleScriptIO& io);
    void DetermineMissType();
    MISS_REASON GetHitResult() const;
    MISS_REASON GetMissReason() const;
    BOOL IsHit() const;
    void SetHitResult(MISS_REASON result);
    void SetRemoteCollisionPos(const C3Vector& position);
    C3Vector TransformPositionByTransport();
    void UpdateProgress(float distance);
    CMissile();
    ~CMissile();
    C44Matrix GetPositionMatrix() const;
    void BeginWaitingForModelFX(int32_t disableEffects);
    int32_t WaitForModelFX();
    C3Vector* ResolveTargetPosition(C3Vector* position, WOWGUID* transport);
    void Link(CMissile** link);
    int32_t AttachToVictim(CGUnit_C* victim, uint32_t duration);
    void ClearTargetingEffects();
    void SetReadyToFire(CMissile** list);
    void UpdateImpactPos();
    void CalcMissFade();
    void ApplyTargetTransportOffset(CGObject_C* target, C3Vector* position, float elapsed);
    void FollowGround(const C3Vector& direction, float distance);
    void FireMissiles(const C3Vector* position);
    int32_t PossiblyHandleBounce();
    void HitTarget(CGUnit_C* target, const SpellRec* spell, const SpellVisualRec* visual);
    void HitTargetAreaEffect(const SpellRec* spell, const SpellVisualRec* visual);
    void MissedTarget(CGUnit_C* target, const C3Vector* direction);
    void ReachedTarget(CGUnit_C* target, const C3Vector* direction);
    void HandleMissileTrajectoryCollision(const C3Vector* direction);
    void ComputeModelMatrix(C44Matrix* matrix, const C3Vector* position, const C3Vector* direction);
    void InitializeTrajectory();
    void InstallMotionScriptFunction(int32_t motionId);
    void CalcPosition(int32_t advance);
    void DeleteSelf();
};

#endif
