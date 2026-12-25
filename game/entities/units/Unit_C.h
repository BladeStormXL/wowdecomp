#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/base/Types.h"
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/models/M2Model.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/Combat.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitThreats.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellTable.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/sound/SoundInterface2.h"
#include "game/network/Types.h"
#include "game/data/cache/CreatureStats.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "game/entities/effects/WTOBJECT.h"

enum UNIT_FACING_CONSTANTS : uint32_t {
    NUM_SAVED_FACING_DELTAS = 4,
};

class CGPlayer_C;
class CGWorldFrame;
class CGPartyPetState;
class CGChatBubbleFrame;
class CGGameObject_C;
class CGNamePlateFrame;
class CM2Model;
class CMovementShared;
class CCharacterComponent;
class CEffect;
struct CVar;
class CMissile;
struct CMapEntity;
class C3Spline_CatmullRom;
struct CClientMoveUpdate;
struct CClientObjCreate;
class CGCorpse_C;
class CAaSphere;
class C2Vector;
class SummonPropertiesRec;
struct MissileCollisionData;
class CVehicle_C;
class CVehicleCamera_C;
class CVehiclePassenger_C;
class ItemDisplayInfoRec;
struct MountTransitionObject;
class SpellRec;
struct PendingSpellCast;
class CDataStore;
struct CMovementStatus;
class C44Matrix;
class M2BoneSequenceInfo;
class PetPersonalityRec;
class FactionTemplateRec;
class VehicleRec;
class VehicleSeatRec;
class ChrClassesRec;
class ChrRacesRec;
class NameCache;
struct SpellCastTargetPoint;
class PendingSpellCastData;
class CreatureDisplayInfoExtraRec;
class CreatureDisplayInfoRec;
class CreatureModelDataRec;
class CreatureSoundDataRec;
class CreatureStats_C;
class UnitBloodLevelsRec;

struct AnimSlot {
    uint32_t m_animId;
    uint32_t m_variation;
    uint32_t m_time;
    float m_speed;
    uint32_t unknown_0010;
    uint32_t unknown_0014;
    uint32_t unknown_0018;
    uint32_t unknown_001C;
};

class CSmoothAngle {
    public:
    float m_value;
    float m_velocity;

    void Chase(const float* target, float rate, float elapsed);
};

struct QUESTGIVEREMOTENODE {
    uint32_t delay;
    int32_t emoteID;
};

struct QUESTGIVEREMOTEQUEUE {
    uint32_t m_count;
    QUESTGIVEREMOTENODE* m_nodes;
};

struct DelayedSpellVisualKit {
    enum ACTIVATION_TYPE : int32_t {
        WAIT_FOR_BEAM = 0,
        SCHEDULED = 1,
    };

    enum TIMING : int32_t {
        BEAM_WAIT_TIMEOUT_MS = 10000,
    };

    enum DELAY_FLAGS : uint32_t {
        HAS_POSITION = 0x1,
        PLAY_ANIM = 0x2,
        HARMFUL = 0x4,
        IN_USE = 0x8,
        PLAY_ANIM_OR_HARMFUL = 0x6,
    };

    int32_t m_spellId;
    int32_t m_kitId;
    SPELL_VISUAL_KIT_TYPE m_kitType;
    C3Vector m_position;
    WOWGUID m_targetGuid;
    int32_t m_lightningAttachment;
    uint32_t m_flags;
    ACTIVATION_TYPE m_activationType;
    int32_t m_activationTime; // Scheduled playback time or beam-wait expiry.
};

class CGUnitVirtualItem {
    public:
    uint8_t m_classID;
    uint8_t m_subclassID;
    uint8_t m_soundOverrideSubclassID;
    uint8_t m_material;
    uint8_t m_inventoryType;
    uint8_t m_sheatheType;
    uint8_t m_pad [2];
};

class UnitBloodRec;
// Skinning result kind (SPELL_EFFECT_SKINNING misc value); names follow the UNIT_SKINNABLE_* tooltip tokens.
enum SKINNING_TYPE : uint32_t {
    SKINNING_TYPE_LEATHER = 0,
    SKINNING_TYPE_HERB = 1, // CREATURE_TYPE_FLAG_SKIN_WITH_HERBALISM
    SKINNING_TYPE_ROCK = 2, // CREATURE_TYPE_FLAG_SKIN_WITH_MINING
    SKINNING_TYPE_BOLTS = 3, // CREATURE_TYPE_FLAG_SKIN_WITH_ENGINEERING
    NUM_SKINNING_TYPES = 4,
};

// Added to an NPC's combat reach to get the distance it can be interacted with from
// (ERR_TOO_FAR_TO_INTERACT past it). Name inferred.
constexpr float NPC_INTERACT_DISTANCE = 4.0f;

#ifdef WOWDECOMP_DEBUG_FEATURES
struct ATTACKROUNDINFO;
#endif

class CGUnit_C : public CGObject_C, public CGUnit {
    friend class SI2; // (inferred) uses GetSoundData
    friend class CMissile; // (inferred) uses PlayBaseAnimation
    public:
    // UpdateAmmoModel request marker: infer AMMO/THROWN from the ranged item.
    static constexpr uint32_t AUTO_AMMO_INVENTORY_TYPE = 30;
    int32_t InitializeExtendedDisplay(CGPlayer_C* player, BOOL hasDisplayInfo);
    void ApplyComponentItemsFromEffects();
    void AddHandItem(int32_t hand);
    void ClearWeaponTrail(int32_t hand);
    BOOL IsPlayingUnarmedAnim();
    float GetMeleeChanceToCrit() const;
    float GetHealthRegenRateFromSpirit() const;
    float GetManaRegenRateFromSpirit() const;
    CGUnit_C* GetVehicleUnit() const;
    void SetWeaponTrail(CM2Model* model, uint32_t hand);
    static void InitActiveMover(const WOWGUID& guid);
    void VehiclePassengerUpdateWorldCameraState(VehicleRec* vehicleRec, VehicleSeatRec* seatRec, uint32_t startTime, uint32_t endTime);
    void VehiclePassengerUpdateWorldCameraStateInstantly();
    int32_t ClampRawAngleToLegalFacingRange(float& angle) const;
    static void UpdateMissileTrajectoryTargeting();
    void AuraVisionUpdated(uint8_t vision);
    bool IsSpellKnown(int32_t spellId);
    bool IsSpellSuperceded(int32_t spellId);
    void SetLocalClientControl(bool control);
    static void Initialize();
    static void Shutdown();
    static void PostShutdown();
    static BOOL HandleMonsterMovePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static BOOL HandleMovementPacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static BOOL HandleSpeedChangePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static void RegisterMirrorHandlers();
    static void UnregisterMirrorHandlers();
    static BOOL s_initialized;
    static void StopMissileTrajectoryTargeting();
    static void RenderMissileTrajectoryTargetingTexture();
    static void UnitNameplatesReposition(CGWorldFrame* worldFrame);
    static void UpdateAllSmoothFacing();
    static void ClearNamePlateFocus();
    static void SetNamePlateFocus(const C2Vector& position);
    static void NamePlateClearAll();
    // Why a unit is registered for script events: one bit per unit token family that refers to it
    // (inferred from the code setting each bit; only zero/non-zero is read back).
    enum SCRIPT_REGISTRATION_FLAGS : uint32_t {
        SCRIPT_REGISTRATION_NONE = 0x0,
        SCRIPT_REGISTRATION_PLAYER = 0x1,
        SCRIPT_REGISTRATION_PET = 0x2,
        SCRIPT_REGISTRATION_PARTY = 0x10,
        SCRIPT_REGISTRATION_PARTY_PET = 0x20,
        SCRIPT_REGISTRATION_RAID = 0x100,
        SCRIPT_REGISTRATION_RAID_PET = 0x200,
        SCRIPT_REGISTRATION_TARGET = 0x1000,
        SCRIPT_REGISTRATION_FOCUS = 0x2000,
        SCRIPT_REGISTRATION_ARENA = 0x4000,
    };

    // Deferred name plate refresh requests, named after their NamePlate* setters.
    enum NAMEPLATE_FLAGS : uint32_t {
        NAMEPLATE_FLAG_RESORT_ALL = 0x1,
        NAMEPLATE_FLAG_UPDATE_LEVELS = 0x2,
        NAMEPLATE_FLAG_UPDATE_COLOR = 0x4,
    };

    // Click-to-move tracking state.
    enum TRACKING_FLAGS : uint32_t {
        TRACKING_FLAG_NONE = 0x0,
        TRACKING_FLAG_SELF_MOVE = 0x1, // Set while Tracking* issues its own local move, turn or pitch, so the local handlers keep the target.
        TRACKING_FLAG_FACING_REACHED = 0x2,
        TRACKING_FLAG_PITCH_REACHED = 0x4,
    };

    static WOWGUID s_activeMover;
    static uint32_t s_trackingType;
    static float s_trackingFacing;
    static uint32_t s_namePlateFlags; // NAMEPLATE_FLAGS
    static uint32_t s_missileTrajectoryTargetingSpell;
    static uint32_t s_pitchMissileTrajectoryTargetingNextFrame;
    static CVar* s_showFootPrintParticles;
    static CVar* s_cvPathingDistTolerance;
    static const uint32_t s_impactTypes[4];
    static C3Vector s_trackingPosition;
    static float s_trackingDirection;
    static VehicleSeatRec* s_vehiclePassengerCameraSeat;
    static VehicleRec* s_vehiclePassengerCameraVehicle;
    static uint32_t s_vehiclePassengerCameraActive;
    static int32_t s_dismountSoundKitId;
    static WOWGUID s_lastNPCSoundGUID;
    static uint32_t s_flightStatusTime;
    static CMapEntity* s_trajectoryWorldObjects[2];
    static CM2Model* s_trajectoryModels[2];
    static C3Vector* s_trajectoryPoints;
    static WOWGUID s_deferredClientControlUpdateGUID;
    static uint8_t s_deferredClientControlUpdateState;
    static void SetDeferredClientControl(WOWGUID guid, uint8_t state);
    static float s_unknown_CA11D0;
    static uint32_t s_trackingStuckCount;
    static WOWGUID s_trackingGUID;
    static uint32_t s_trackingFlags; // TRACKING_FLAGS
    static CGNamePlateFrame* s_namePlateFocus;

    static const char* GetDisplayClassNameFromRecord(const ChrClassesRec* rec, int32_t sex, int32_t* displaySex);
    static const char* GetDisplayRaceNameFromRecord(const ChrRacesRec* rec, int32_t sex, int32_t* displaySex);
    static const char* GetDisplayClassName(const CGUnit_C* unit, const NameCache* name);
    static const char* GetDisplayRaceName(const CGUnit_C* unit, const NameCache* name);
    static const char* GetDisplayRaceName(const CGUnit_C* unit, const NameCache* name, int32_t* displaySex);
    static const char* GetDisplayClassName(const CGUnit_C* unit, const NameCache* name, int32_t* displaySex);
    static int32_t GetDisplayRaceGender(const CGUnit_C* unit, const NameCache* name);
    static int32_t GetDisplayClassGender(const CGUnit_C* unit, const NameCache* name);
    static void ClientInitialize();
    static void NamePlateSetResortAll(bool enable);
    static void NamePlateUpdateLevels(bool enable);
    static void NamePlateUpdateColor(bool enable);
    static uint32_t GetTrackingType();
    static float GetTrackingTurn();
    static void PitchMissileTrajectoryTargetingNextFrame();
    static void SetMissileTrajectoryTargetingSpell(uint32_t spellId);
    static int32_t __stdcall GetRecordForTitle(int32_t maskId);
    static BOOL __stdcall UnitCanGossip(CGUnit_C* unit);
    static BOOL __stdcall IsTwoHanded(const CGUnitVirtualItem* item);
    static bool FactionHasReputation(int32_t factionId);
    static BOOL __stdcall MaybeDeferTeleport(const WOWGUID* transport);
    static void VehiclePassengerInitWorldCameraState();
    static bool __stdcall IsSpellAllowedInArena(const SpellRec* spell);
    static void ApplyGuildTabard(int32_t guildId, const WOWGUID& guid, void* param, bool apply);
    static WEAPONMODE __stdcall ResolveSheathState(WEAPONMODE weaponMode, const CGUnitVirtualItem* mainHand, const CGUnitVirtualItem* offHand);
    static bool __stdcall IsAreaInAreaGroup(int32_t areaId, int32_t areaGroupId, int32_t* checked);
    static float __fastcall ComputeTrackingElevationAngle(const C3Vector& position, const C3Vector& target);
    static void InitMissileTrajectorySystem();
    static void ShutdownMissileTrajectorySystem();
    static void UpdateVehicleUISliders(CGUnit_C* unit, const VehicleRec* vehicleRec);
    static void AnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    static void MountAnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param);

    float m_swimDepth;
    CMovement_C m_movementData;
    float m_smoothFacing;
    float m_smoothSwimPitch;
    float m_smoothSwimRoll;
    float m_smoothFacingTarget;
    int32_t unknown_08E0;
    float unknown_08E4 [3];
    int32_t m_splashSoundKitId;
    UnitSound* m_sound; // Port: the sounds it holds a handle on, null while it holds none
    uint32_t m_floodsafeTurnPitch [4];
    OBJECT_EFFECT_STATE m_animEffectStates [3];
    const CreatureStats_C* m_stats;
    const CreatureDisplayInfoRec* m_displayInfo;
    const CreatureDisplayInfoExtraRec* m_displayInfoExtra;
    const CreatureModelDataRec* m_modelData;
    const CreatureSoundDataRec* m_soundData;
    const CreatureSoundDataRec* m_soundDataOverride;
    const UnitBloodLevelsRec* m_bloodRec;
    CEffect* m_fishingLineEffect;
    CEffect* m_auraEffects;
    CMissile* unk_0988;
    CM2Model* m_mountModel;
    float m_mountScale;
    uint8_t m_skipMountAlpha;
    uint32_t m_virtualItemDisplayId [NUM_VIRTUAL_MONSTER_SLOTS];
    CGUnitVirtualItem m_virtualItem [NUM_VIRTUAL_MONSTER_SLOTS];
    uint32_t m_nextBreathCheckTime;
    int32_t m_mountDisplayId;
    const MountTransitionObject* m_mountTransitionObject;
    CEffect* m_mountTransitionEffect;
    uint32_t m_mountTransitionSpellId;
    uint32_t m_critterDisplayCreatureId;
    int32_t m_displayId;
    C3Vector m_groundNormal;
    uint32_t m_targetChangeTime;
    uint32_t m_lastMissileTime;
    CMissile* m_missileList;
    CMissile* m_pendingMissiles;
    uint8_t m_shapeshiftSuppressed;
    UNITSTANDSTATE m_animStandState;
    QUESTGIVEREMOTENODE m_emoteQueue [4];
    uint32_t m_nextBloodPoolTime;
    CCombatClient m_combat;
    uint32_t m_stopAttackSent;
    uint32_t m_clientFlags; // UNIT_CLIENT_FLAGS
    uint32_t m_clientFlags2; // UNIT_CLIENT_FLAGS2
    uint32_t m_animFlags; // UNIT_ANIM_FLAGS
    int32_t m_footprintTextureId;
    int32_t m_terrainTypeId;
    float m_footprintLength;
    float m_footprintWidth;
    float m_footprintParticleScale;
    float m_lastSentFacing;
    float m_lastSentPitch;
    uint32_t m_nextRippleTime;
    uint8_t m_castCount;
    int32_t m_castSpellId;
    int32_t m_castSchoolImmunities;
    int32_t m_castImmunities; // Mechanic mask, 1 << SPELL_MECHANIC
    UnitCast* m_cast; // Port: the cast and the channel it shows, null while it shows neither
    uint32_t m_pendingModelAuraSpellId;
    uint32_t m_scriptRegistration;
    float m_renderFacing;
    float m_facingVelocity;
    float m_facingBlend;
    CSmoothAngle m_smoothTarget;
    float m_turnDelta [NUM_SAVED_FACING_DELTAS];
    float m_scriptedFacing;
    uint32_t m_lastTurnTimeMs;
    uint32_t m_lootableTime;
    int32_t m_mountFootprintTextureId;
    float m_mountFootprintLength;
    float m_mountFootprintWidth;
    uint32_t unknown_0AE4 [3];
    C3Vector m_animEventPosition;
    CEffect* m_procEffects;
    uint32_t unknown_0B00 [3];
    float m_selectionRadius;
    uint32_t m_flashStartTime;
    CImVector m_flashColor;
    uint32_t m_flashDelay;
    uint32_t m_flashDuration;
    uint8_t m_proceduralFadeAlpha;
    uint8_t unknown_0B21 [3];
    uint32_t m_proceduralFadeType;
    uint32_t m_proceduralFadeStart;
    uint32_t m_proceduralFadeDuration;
    uint32_t m_proceduralFadeEndAlpha;
    uint32_t m_pendingWeaponTrailColor;
    uint32_t m_pendingWeaponTrailDuration;
    float m_modelScale;
    CM2Model* m_rangedWeaponModel;
    CM2Model* m_ammoModel;
    uint32_t m_ammoDisplayId;
    CCharacterComponent* m_characterComponent;
    WTOBJECT* m_weaponTrails [2];
    WEAPONMODE m_previousSheatheState;
    WEAPONMODE m_sheatheState;
    TSGrowableArray<WOWGUID> m_chainSpellTargets;
    C3Vector m_chainSpellLocation;
    int32_t m_mountAnimBehaviorId;
    int32_t m_animTier;
    int32_t m_splitBone;
    int32_t m_meleeAttackAnimId;
    int32_t m_pendingAnimId;
    int32_t m_awaitingEndAnimId;
    int32_t unknown_0B94;
    UnitCombatRound* m_attackRound; // Port: its last round as an attacker, null while none waits for its end
    UnitNamePlate* m_namePlate; // Port: what it keeps for its name plate, null while it shows none
    CGChatBubbleFrame* m_chatBubble;
    WOWGUID m_masterLooter;
    WOWGUID m_looter;
    UnitAuras* m_auras; // Port: its aura slots, null until the first one is made
    uint8_t m_auraEffectMask [(TOTAL_AURAS + 7) / 8]; // One bit per SPELL_AURA present
    TSGrowableArray<DelayedSpellVisualKit> m_delayedSpellVisualKits;
    uint32_t m_lightningSequence;
    CVehicle_C* m_vehicle;
    CVehiclePassenger_C* m_vehiclePassenger;
    CVehicleCamera_C* m_vehicleCamera;
    int32_t m_missileTrajectorySpell;
    uint32_t m_missileTrajectoryCastId;
    uint32_t m_missileTrajectoryStart;
    uint32_t m_missileTrajectoryEnd;
    uint8_t m_missileTrajectoryReleased;
    uint32_t m_wheelMask;
    float m_wheelAngles [NUM_WHEEL_KEY_BONES];
    uint32_t m_lastWheelUpdateTime;
    int32_t m_specialIdleAnim;
    CM2Model* m_precastMissileModel;
    uint8_t m_precastCastCount;
    int32_t m_predictedHealth;
    int32_t m_predictedPower [NUM_POWER_TYPES];
    uint32_t m_powerRegenRemainder;
    uint32_t m_manaRegenInterruptTime;
    UnitThreats* m_threats; // Port: its threat list, null while the list is empty and it attacks nobody

    virtual void GetAFKText(char* buffer, uint32_t size) const;
    virtual void GetDNDText(char* buffer, uint32_t size) const;
    virtual void GetGMText(char* buffer, uint32_t size) const;
    virtual void GetDevText(char* buffer, uint32_t size) const;
    virtual void PlayUnitSound(UNITSOUNDTYPE soundType, BOOL force);
    virtual void PlayFoleySound();
    protected:
    virtual uint32_t GetImpactType() const;
    public:
    virtual const CGUnitVirtualItem* GetDefendingItem() const;
    virtual bool IsDeadOrGhost() const;
    virtual const CGUnitVirtualItem* GetVirtualItem(VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) const;
    virtual int32_t GetVirtualItemDisplayRec(VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) const;
    virtual uint32_t GetVirtualItemDisplayID(VIRTUAL_MONSTER_SLOT slot) const;
    virtual UNITSTANDSTATE GetClientStandState() const;
    virtual int32_t GetSpellRank(const SpellRec* spell) const;
    virtual void GetDefenseSkillRank(int32_t& rank, int32_t& bonus) const;
    virtual void GetAttackSkillRank(int32_t hand, int32_t& rank, int32_t& bonus) const;
    void GetRangedAttackSkillRank(int32_t& rank, int32_t& bonus);
    double GetHealthModifier();
    double GetPowerModifier();
    virtual int32_t GetSpellCastingTime(const SpellRec* spell) const;
    virtual float GetPitch() const;
    BOOL ShouldFadeout() override;
    C3Vector GetRawPosition() const override;
    float GetRawFacing() const override;
    uint64_t GetTransportGUID() const override;
    BOOL CanBeTargetted() const override;
    BOOL IsHighlightSuppressed() const override;
    CM2Model* GetObjectModel() const override;

    bool IsVehicle() const {
        return this->GetVehicleRec() != nullptr;
    }

    CM2Model* GetCharacterModel() const {
        return this->m_worldModel;
    }

    const WOWGUID& GetGUID() const {
        return this->m_obj->m_guid;
    }
    float GetBaseAlpha() const override;
    BOOL IsQuestGiver() const override;
    void UpdateInteractIcon() override;
    void UpdateInteractIconAttach() override;
    void UpdateInteractIconScale() override;
    void ApplyAlpha(uint32_t time) override;
    float GetTrueScale() const override;
    C44Matrix GetMatrix() const override;
    protected:
    BOOL ShouldFadeIn() const override;
    public:
    int32_t GetModelFileName(const char** name) const override;
    C3Vector GetNamePosition() const override;
    float GetFacing() const override;
    float GetRenderFacing() const override;
    bool IsTransport() const override;
    int32_t AddPassenger(CPassenger* passenger, int32_t reason) override;
    C3Vector GetPosition() const override;
    void Disable() override;
    void UpdateWorldObject(int32_t skipEntityUpdate) override;
    void PreAnimate(CGWorldFrame* worldFrame) override;
    void RefreshInteractIcon() override;
    void ScaleChangeUpdate() override;
    void ScaleChangeFinished() override;
    void Render() override;
    int32_t GetSelectionHighlightColor(CImVector* color) const override;
    BOOL CanHighlight() const override;
    void ObjectNameVisibilityChanged() override;
    int32_t UpdateObjectNameString(int32_t flags, char* buffer, uint32_t size) override;
    const char* GetObjectName() const override;
    BOOL ShouldRenderObjectName(uint32_t flags) const override;
    void OnRightClick() override;
    void UpdateDisplayInfo(BOOL force) override;
    int32_t Animate(float elapsed) override;
    void ModelLoaded(CM2Model* model) override;
    void ShouldRender(uint32_t flags, int32_t& culled, int32_t& hidden) override;
    void Reenable() override;
    void PostReenable() override;
    void CleanUpVehicleBoneAnimsBeforeObjectModelChange() override;
    void OnReceiveMirrorImageDataFromServer(CDataStore* msg);
    void RenderTargetSelection() const override;
    void RenderPetTargetSelection() const override;
    void OnSpecialMountAnim() override;
    const SpellVisualRec* GetAppropriateSpellVisual(const SpellRec* spellRec, SpellVisualRec& visual, int32_t visualId, int32_t lowViolenceVisualId) const override;
    void ConnectToLightningThisFrame(uint32_t spellId, int32_t attachment) override;

    bool IsActivePlayer() const;
    CGUnit_C(uint32_t time, const CClientObjCreate& create);
    ~CGUnit_C() override;
    void DestroyVehicleData(int32_t removePassengers);
    void SignalPlayerLosesVehicleDataEvent();
    void OnDeath();
    void PostInit(uint32_t time, const CClientObjCreate& create, bool reenable);
    void SetClientInitData(const CClientObjCreate& create, bool activeMover);
    void SetStorage(uint32_t* storage, uint32_t* saved);
    void SetUpdateInfo(const CClientMoveUpdate& update, int32_t activeMover);
    BOOL IsActiveMover() const;
    float GetDistanceToPos(const C3Vector& pos) const;
    VehicleRec* GetVehicleRec() const;
    uint32_t GetAuraCount() const;
    int32_t GetAuraSpellId(uint32_t index);
    BOOL IsMounted() const;
    void UpdateFloodsafeMoveEvents(uint32_t time);
    void PostAnimate(CGWorldFrame* worldFrame);
    AuraData* GetAura(uint32_t index);
    uint8_t GetAuraFlags(uint32_t index);
    uint8_t GetAuraLevel(uint32_t index);
    uint8_t GetAuraStackCount(uint32_t index);
    BOOL IsControllable() const;
    VehicleSeatRec* GetVehicleSeatRec(uint8_t seat) const;
    void PreStartUpdatingMissileTrajectory(int32_t spellId, uint32_t castId);
    void StartUpdatingMissileTrajectory(int32_t spellId, uint32_t start, uint32_t end);
    void StopUpdatingMissileTrajectory(int32_t spellId);
    BOOL IsUpdatingMissileTrajectory() const;
    BOOL IsMissileTrajectoryUpdateWaitingForMissileRelease() const;
    void SendFinalMissileTrajectoryUpdate();
    int32_t ComputeMissileTrajectory(const SpellRec* spell, float* pitch, float* speed, C3Vector* launch, C3Vector* impact, float* time, C3Vector* points, uint32_t* count, int32_t preview);
    void GetMissileCollisionSphere(CAaSphere* sphere, const C2Vector& direction) const;
    void CorrectTrajectoryOfPendingMissiles(uint8_t castId, const C3Vector* impact, float pitch, float speed, float time);
    int32_t OverrideMissileFirePos(C3Vector* position, const SpellRec* spell);
    bool IsLocalClientControlled() const;
    void FreeComponent();
    uint32_t GetCombatReadyAnim() const;
    BOOL ChooseRangedLoadAnim(uint32_t selectionMask, uint32_t* anim) const;
    void RemoveMountModel();
    void RotateFacing(float delta);
    uint32_t GetCreatureFamily() const;
    void SaveChainSpellLocation(const C3Vector* location);
    void StartMountTransition(const MountTransitionObject* transition, CEffect* effect);
    void StopMountTransition();
    bool IsStandStateSplitBody() const;
    const char* GetDisplayBakeName() const;
    const char* GetPortraitTextureName() const;
    uint32_t GetPortraitDisplayId();
    void SetAnimEventPosition(const C3Vector* position);
    void SetCastingSpell(uint8_t castCount, int32_t spellId);
    void SetCastSchoolImmunities(int32_t immunities);
    void SetCastImmunities(int32_t immunities);
    void SetCastingAutoRepeat(bool enable);
    void SetCastingAnim(bool enable);
    bool IsBossMob() const;
    bool IsLinkAll() const;
    bool HasNoShadowBlob() const;
    bool ShowFactionTooltip() const;
    bool IsTreatAsRaidUnit() const;
    bool IsForceGossip() const;
    bool CanInteractWhileDead() const;
    bool IsTracked() const;
    bool CanInteract(const CGGameObject_C* gameObject) const;
    void OnFlagChangedActivePlayer(uint32_t oldFlags, uint32_t changed);
    uint32_t GetSkinningType() const; // SKINNING_TYPE
    void GetCursorFile(int32_t unable, char* buffer, uint32_t size) const;
    bool MountedCombatAllowed() const;
    bool CanAidPlayers() const;
    uint64_t GetLooter() const;
    uint64_t GetMasterLooter() const;
    void InitWheels();
    int32_t GetPredictedHealth() const;
    void SetPredictedHealth(int32_t health);
    float GetMaxCameraHeight() const;
    CREATURE_CLASSIFICATION GetCreatureClassification() const;
    BOOL IsDeepInLiquid() const;
    bool DoNotLogDeath() const;
    CGUnit_C* GetControllingPlayer();
    BOOL IsDisarmed(int32_t hand) const;
    const char* GetUnitTitle() const;
    BOOL HasBakedNpcTexture() const;
    uint32_t GetDisplayRace() const;
    UNIT_SEX GetDisplaySex() const;
    uint32_t GetShapeshiftForm() const;
    BOOL IsInMelee() const;
    BOOL IsInCombat() const;
    void UnRootEffects();
    uint64_t GetCreatorGuid() const;
    bool CanGainXP() const;
    BOOL IsPVPLeader() const;
    uint32_t GetBasePowerForType(POWER_TYPE powerType) const;
    uint32_t GetCanFly() const;
    BOOL IsInMeleeRange(CGUnit_C* target) const;
    bool IsClientControlled() const;
    void OnCollideFallReset(uint32_t time);
    int32_t OnCollideFallLandNotify(uint32_t time, uint32_t oldFlags, uint32_t oldFlags2, int32_t jumping);
    void SendSplineDone(uint32_t time, uint32_t splineId);
    void RequestMirrorImageData();
    BOOL ChooseSpecialIdleAnim(uint32_t selectionMask, uint32_t* anim) const;
    BOOL ChooseEmoteAnim(uint32_t selectionMask, uint32_t* anim) const;
    uint32_t GetCurrentTorsoAnimId() const;
    uint32_t GetCurrentBaseAnimId() const;
    uint32_t GetCurrentMountAnimId() const;
    void GetCurrentAnimationInfo(M2BoneSequenceInfo* mount, M2BoneSequenceInfo* base, M2BoneSequenceInfo* torso, BOOL keepFinished) const;
    int32_t FindDefaultAnimForTier(int32_t tier, uint32_t* anim) const;
    CreatureModelDataRec* GetModelData() const;
    BOOL CanBeLooted(uint32_t time) const;
    void ModifyPredictedHealth(int32_t delta);
    void InitPredictedPower();
    void SetManaRegenInterrupt();
    BOOL UsesNpcBakedTexture() const;
    int32_t OverrideAnimForFlying(uint32_t* anim) const;
    int32_t GetCreatureType() const;
    PetPersonalityRec* GetPetPersonality() const;
    BOOL IsControlledByViewer() const;
    bool CanAttack(const CGUnit_C* unit) const;
    BOOL CanEquipItemsInThisForm() const;
    uint32_t GetVoiceSex() const;
    bool IsShapeShifted() const;
    void PreemptivelyCancelShapeshift();
    void CancelShapeshift();
    bool IsCancelShapeshiftAtFlightMaster() const;
    BOOL IsAutoTracking() const;
    bool IsActiveMoverTracking(uint32_t typeMask) const;
    void TrackingMakeRelativeTo(const C44Matrix* transform, float facing);
    const char* GetFrameScriptText(const char* token, int32_t count) const;
    const char* GetFrameScriptFormat(const char* token, int32_t count) const;
    uint64_t GetAuraCaster(uint32_t index);
    void KillCreatureLoopSound();
    bool GetWeaponSwingType(bool offhand, WEAPONSWING_SOUNDTYPES* swingType) const;
    void PlayStandSound();
    int32_t GetNewNPCSoundCount(int32_t count, int32_t* soundKitId, int32_t* soundIndex) const;
    void PlayEmoteStateSound(const C3Vector* position);
    SI2_SOUND_GROUP GetUnitSoundKitIndex(UNITSOUNDTYPE soundType) const;
    void VehiclePassengerOnUninit();
    BOOL HasVehicleTransport() const;
    BOOL IsSeatedInVehicle() const;
    uint32_t IsStrafingDisabled() const;
    uint32_t IsVehicleCurrentlyUnstoppable() const;
    const CGUnitVirtualItem* GetParryingItem(bool offhand) const;
    int32_t GetUnitSize() const;
    const CGUnitVirtualItem* GetAttackingWeapon(COMBATHAND hand, bool requireLoadedModel) const;
    void StopAttack();
    bool IsInVehicle() const;
    // INLINED: 4.1 keeps it out of line (CGUnit_C::IsVehicleExitVoluntary() const).
    uint32_t IsVehicleExitVoluntary() const {
        return this->m_movementData.m_moveFlags2 & MovementFlags2::MOVEFLAG2_VEHICLE_EXIT_VOLUNTARY;
    }
    float GetTorsoAnimProgress() const;
    void BuildSmoothMatrix(C44Matrix& matrix) const;
    BOOL IsLooting() const;
    void ClearPrecastMissileModel(uint8_t castCount);
    uint64_t GetCameraRelativeTo() const;
    void SetMaxAlpha(float alpha);
    void PlaySplashSound(const C3Vector* position);
    void PlayAISound(int32_t soundKitId);
    void ShowPlayerPVPHonorGained(WOWGUID victim, int32_t rank, int32_t honor);
    void PlayDismountSound();
    void Dismount();
    CGUnit_C* FindRootVehicle(CGUnit_C* stop);
    CGUnit_C* GetRootVehicleUnit();
    void PlayVehicleExitEndAnimation(const VehicleSeatRec* seat, uint32_t anim);
    CGUnit_C* FindRootVehicleOfPassengerChain(CGUnit_C* stop);
    BOOL VehiclePassengerIsTransitionAllowed(const VehicleSeatRec* seat, BOOL checkSeat) const;
    BOOL ShouldUseVehicleSeatExitAnimation(const VehicleSeatRec* seat) const;
    BOOL IsRunning() const;
    BOOL ChooseMovementAnim(uint32_t selectionMask, uint32_t* anim) const;
    float GetStandHeight() const;
    C3Vector BuildSmoothPosition() const;
    C3Vector GetMissileFirePosition() const;
    void StartProceduralFade(uint8_t alpha, uint32_t type, uint32_t time, uint32_t hold, uint32_t endAlpha);
    bool AnimSuppressesMovement() const;
    BOOL ChooseSubmergeAnim(uint32_t selectionMask, uint32_t* anim) const;
    CAaBox GetStandBox() const;
    uint32_t GetHappinessIndex() const;
    bool DoNotPlayWoundAnim() const;
    void CreateFishingLineEffect();
    BOOL ChooseFallAnim(uint32_t* anim) const;
    void SaveChainSpellTargets(const TSStackArray<WOWGUID>& targets);
    bool HasAuraBySpellId(int32_t spellId);
    bool HasAuraActive(int32_t spellId);
    int32_t GetAuraIndex(int32_t spellId);
    bool IsVehiclePreventingTurning() const;
    bool IsAlteredFormTransitionPreventingMovement() const;
    void SetImpactKitEffect(bool offhand, const ATTACKROUNDINFO* info, const C3Vector* position);
    bool IsPetBarUsed() const;
    void ConvertVehicleCameraRelativeFacingToTransportRelativeFacing(float& facing);
    void ResetSmoothFacing();
    float GetSmoothFacing() const;
    void UpdateSmoothFacing(float* facingOffset);
    void ChooseDefaultAnim(uint32_t& anim, BOOL force) const;
    void UpdateSelectionRadius();
    void OnRemoteMissileTrajectoryCollision(MissileCollisionData* data);
    UNIT_REACTION UnitReaction(const CGCorpse_C* corpse) const;
    void PlayNPCSound(bool greeting);
    bool CanCurrentFormMount() const;
    SummonPropertiesRec* GetSummonProperties() const;
    bool CanTurnWhileCasting() const;
    void UpdateAmmoModel(uint32_t displayId, uint32_t invType);
    void PlayDeathThud();
    void OnFlightLocal(uint32_t eventTime, int32_t flying);
    void OnMoveStartLocal(uint32_t eventTime, int32_t forward);
    void OnMoveStopLocal(uint32_t eventTime);
    void OnStrafeStartLocal(uint32_t eventTime, int32_t left);
    void OnStrafeStopLocal(uint32_t eventTime);
    void OnTurnStartLocal(uint32_t eventTime, int32_t left);
    void OnTurnStopLocal(uint32_t eventTime);
    void OnPitchStartLocal(uint32_t eventTime, int32_t up);
    void OnPitchStopLocal(uint32_t eventTime);
    void OnAscendDescendStartLocal(uint32_t eventTime, int32_t ascend);
    void OnAscendDescendStopLocal(uint32_t eventTime);
    void OnFallLocal(uint32_t eventTime);
    void ChangeStandState(UNITSTANDSTATE standState);
    void TryJumpOrAscend(uint32_t eventTime);
    int32_t ProcessLocalMoveEvent(uint32_t eventTime, uint32_t msgId, bool send, float value, uint32_t index, uint64_t transport, uint8_t seat);
    int32_t SendMovementUpdate(uint32_t time, uint32_t messageId, float value, uint32_t index, uint64_t transport, uint8_t seat);
    int32_t BuildMovementUpdate(uint32_t time, uint32_t msgId, CDataStore* msg, float value, uint32_t index);
    BOOL IsAllowedToSendMessage(uint32_t msgId) const;
    void SendTimeSkip(uint32_t skip);
    int32_t HandleFloodsafeTurnEvent(uint32_t time, uint32_t msgId);
    int32_t HandleFloodsafePitchEvent(uint32_t time, uint32_t msgId);
    int32_t FlushFloodsafeMoveEvents(uint32_t time);
    BOOL IsBelowHalfBaseSpeed() const;
    void CancelRangedMode();
    bool CanAutoInteract() const;
    BOOL IsLowPrioritySelection(uint32_t time);
    int32_t GetCursorOverride(int32_t unable);
    bool CanAutoUnshift() const;
    BOOL IsInPartyOrRaid() const;
    bool CanBeSpellClickedByLocalPlayer(const CGPlayer_C* player) const;
    bool CanInteractNow(const CGUnit_C* unit) const;
    bool CanAutoStand() const;
    void SetTrackingDirection(const C3Vector& direction);
    void MoveEventHappened(uint32_t msgId);
    void HandlePendingTrackEvents();
    void ToggleRunModeLocal(uint32_t eventTime);
    bool CanAssist(const CGCorpse_C* corpse) const;
    void CheckLoopSound();
    C3Vector GetAttachmentPosition(uint32_t attachId, const C3Vector* offset);
    void UpdateAuraEffectMask();
    void UpdateObjectEffectAnimationStates();
    bool HasAuraEffect(SPELL_AURA auraType) const;
    void CancelOpenStable();
    void RequestRepopOnLanding();
    C3Spline_CatmullRom* GetSpline();
    float GetSplineElapsedTime();
    float GetSplineDuration();
    BOOL HasAttachmentForEffect(uint32_t id, int32_t raw) const;
    C3Vector GetAttachmentPositionForEffect(uint32_t id, const C3Vector& offset, int32_t raw);
    bool GetFlashColor(uint32_t time, CImVector& color);
    BOOL IsFacingUnchangedSinceSent() const;
    bool ShouldKneelForLoot() const;
    void SetVehicleExitVoluntary(BOOL enable);
    void VehicleExit();
    void VehiclePrevSeat();
    void VehicleNextSeat();
    int32_t SwitchToVehicleSeat(CGUnit_C* vehicle, int32_t virtualSeat);
    bool HasDispellableAura(int32_t dispelType, int32_t harmful, bool mechanic, bool steal);
    void CheckVehicleExitOnCast();
    uint8_t GetActivePlayerFieldBytes0();
    bool GetSpellRequiredLevel(int32_t spellId, int32_t* level);
    bool CheckAndReportSpellInhibitFlags(PendingSpellCast* cast, const SpellRec* spell, const CGItem_C* item);
    void CancelShapeshiftForMount();
    void OnDismissControlledVehicleLocal(uint32_t eventTime);
    void SetEmoteQueue(const QUESTGIVEREMOTENODE* list, uint32_t num);
    void PlayEmotes(const QUESTGIVEREMOTEQUEUE& emotes);
    DelayedSpellVisualKit* DelaySpellVisualKit(int32_t spellId, int32_t kitId, SPELL_VISUAL_KIT_TYPE kitType, const C3Vector* position, WOWGUID targetGuid, BOOL playAnim, BOOL harmful, int32_t lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE activationType, int32_t activationTime);
    C3Vector GetGroundNormal() const;
    bool IsMovingToward(CGObject_C* unitptr) const;
    BOOL ChooseLootAnim(uint32_t selectionMask, uint32_t* animId);
    void OnChangeSeatsOnControlledVehicleLocal(uint32_t eventTime, WOWGUID transport, uint8_t seat);
    BOOL IsInFrontOfTargetWithGuid(const WOWGUID& guid) const;
    void UpdateWorldTransform(float elapsed);
    void SetKeyBoneSequenceSpeed(CM2Model* model, uint32_t boneId, float speed, BOOL force);
    void ReleaseEffectsBySpell(int32_t spellId);
    void SetKeyBoneSequence(CM2Model* model, uint32_t boneId, uint32_t sequenceId, uint32_t variation, uint32_t time, float speed, int32_t blend, int32_t primary, BOOL force);
    BOOL UnsetKeyBoneSequence(CM2Model* model, uint32_t boneId, BOOL blend, BOOL primary, BOOL force);
    void SetBoneSequenceTimeRecursive(CM2Model* model, uint32_t boneId, uint32_t time, BOOL force);
    void UpdateBoneSequenceFlags(CM2Model* model, BOOL freeze, BOOL force);
    void ResetKeyBoneSequences();
    void OnCollideFalling();
    void CreateVehicleData(const CClientObjCreate* create, int32_t vehicleId);
    void InitializeActivePlayerComponent();
    void SetAnimType(uint8_t animTier);
    void RegisterScript(uint32_t flags);
    void UnregisterScript(uint32_t flags);
    void StopNamePlateSpellbar();
    bool IsCastNotInterruptible() const;
    bool CanAutoDismount() const;
    bool ProcessCastNotInterruptible(const SpellRec* spell);
    bool IsNotHostileTo(const CGUnit_C* unit) const;
    bool CanAssist(const CGUnit_C* unit, bool ignoreFlags) const;
    bool CanAttackNow(const CGUnit_C* unit) const;
    bool CanCooperate(const CGUnit_C* unit) const;
    void HandleNPCFeedback();
    CVehicleCamera_C* CreateVehicleCamera();
    bool IsOutdoors() const;
    int32_t GetPredictedPower(POWER_TYPE powerType) const;
    bool IgnoresAuraState(const SpellRec* spell) const;
    bool CheckStealthRules(const SpellRec* spell, int32_t* reason) const;
    bool CheckShapeshiftRules(const SpellRec* spell, int32_t* reason);
    bool AffectedByAura(int32_t auraType, const SpellRec* spell) const;
    bool IsInMyPartyOrRaid(const CGUnit_C* unit) const;
    bool IsInMyParty(const CGUnit_C* unit) const;
    static uint8_t GetThreatSituation(const WOWGUID& guid);
    bool CalculateThreat(const WOWGUID& guid, uint8_t* status, uint8_t* rawPercent, float* percent, int32_t* threat);
    /** Whom the unit attacks, as the server told it: 0 when it named nobody. */
    WOWGUID GetHighestThreatGuid() const {
        return this->m_threats ? this->m_threats->m_highest : WOWGUID();
    }
    /** The entry of somebody on its threat list, null when they are not on it. */
    UnitThreat* FindThreat(const WOWGUID& guid) const;
    UnitThreats& MakeThreats();
    void ReleaseThreatsIfEmpty();
    UnitThreat* CreateThreatEntry(const WOWGUID& guid);
    void UpdateThreat(CDataStore* msg, bool highest);
    bool UpdateThreatEntry(UnitThreat* entry, int32_t highestThreat, bool activePlayer);
    void UpdateThreatStatus();
    void RemoveThreat(const WOWGUID& guid);
    void AddWorldThreatUpdateText(int32_t oldStatus, int32_t newStatus);
    void OnAiReaction(int32_t reaction);
    void DoPowerRegen(POWER_TYPE powerType, uint32_t elapsed);
    void DoPowerRegen(uint32_t elapsed);
    char* GetUnitChosenTitle(char* buffer, uint32_t size, BOOL showTitle, int32_t* lines);
    void RequestTalkEmote(TALKANIMATION index);
    void ChatBubbleShow(int32_t type, const char* text);
    void ChatBubbleRemove();
    void PlayTextEmoteSound(uint32_t emote, uint32_t emoteNum);
    SkillLineAbilityRec* LookupAbility(int32_t spellId);
    int32_t GetAbilitySkillLine(int32_t spellId);
    void SignalPlayerGainsVehicleDataEvent();
    const char* GetUnitName(const char** realm, int32_t followOverride);
    const char* GetVisibleUnitName(const char** realm, int32_t followOverride);
    void SetCharacterModel(CM2Model* model);
    float GetModelScale(uint32_t displayId);
    float GetScaledModelScale(const CreatureDisplayInfoRec* displayInfo, const CreatureModelDataRec* modelData, float* modelScale);
    float GetModelScale(const CreatureDisplayInfoRec* displayInfo, const CreatureModelDataRec* modelData);
    void OnMoveUpdate(uint32_t time, int32_t spline, BOOL postInit);
    void UpdateFlightStatus(uint32_t time);
    void UpdateSwimmingStatus(uint32_t time, int32_t spline);
    void StartSwimming(uint32_t time, int32_t spline);
    void StopSwimming(uint32_t time, int32_t spline);
    float GetHeightAboveGround();
    void VehiclePassengerInit();
    void DestroyVehicleCamera();
    void OnVehicleCameraPossiblyNeeded();
    void UpdateDisplay(uint32_t now);
    void UpdateMissileTrajectory();
    void OnVehicleCameraPossiblyUnneeded();
    int32_t UpdateUnitCollisionBox(int32_t skipFitCheck, BOOL force);
    void CreateUnitMount(BOOL force, int32_t updateCollisionBox);
    void ShowLootEffect();
    void CompleteMountTransition();
    void RefreshComponentItem(int32_t itemSlot);
    void UpdateReaction(bool updatePetColors);
    void ApplyModelFade();
    void ComputeSmoothedSwimMatrix(C44Matrix* matrix, float elapsed, int32_t flying);
    int32_t InitializeComponent();
    void MountTransitionSetCharacterTransform(float elapsed);
    void UpdateMountTransitionModel();
    int32_t DisplayInfoNeedsUpdate();
    BOOL IsDeadOrAttachmentDying();
    void RecreateNamePlate();
    void ScanAuraSpellsOnDisplayUpdate();
    void OnCollideFallLand(uint32_t oldFlags, int32_t jumping);
    void VehiclePassengerOnUpdateTransport(WOWGUID transport, uint8_t seat, BOOL deferred);
    void HandleBloodPool(uint32_t currentTime);
    void NamePlateAddOrUpdate(const C3Vector& position, CGWorldFrame* worldFrame);
    void ReleaseMissiles();
    void ReleaseMissiles(const C3Vector& position);
    BOOL ShouldShowNamePlate(CGWorldFrame* worldFrame, C3Vector* position);
    void UpdateCritterDisplay();
    void CheckApplyPeriodicClientTriggers();
    /** The frame of its name plate, null while it shows none. */
    CGNamePlateFrame* GetNamePlateFrame() const {
        return this->m_namePlate ? this->m_namePlate->m_frame : nullptr;
    }
    void MakeNamePlate(CGNamePlateFrame* frame);
    void ReleaseNamePlate();
    void DestroyNamePlate();
    void NamePlateUpdateRaidTarget();
    void UpdateUnitNameText();
    void HandleScaleUpdate(float scale);
    void NPCFlagChanged(uint32_t oldNPCFlags);
    void OnChannelObjectChanged(WOWGUID oldObject, int32_t oldSpell);
    void OnChannelSpellChanged(int32_t oldSpell);
    void OnDynamicFlagsChanged(uint32_t oldFlags);
    void OnFlag2Changed(uint32_t oldFlags);
    void OnFlagChanged(uint32_t oldFlags);
    void OnLevelChange();
    void AddWorldXPGainText(int32_t xpGain);
    void OnLife(bool deadFlagCleared);
    void OnMountDisplayChanged(int32_t displayId);
    void OnPvPFlagChanged(uint8_t oldFlags);
    void OnVirtualItemChanged(VIRTUAL_MONSTER_SLOT slot, int32_t oldItemId);
    void OnVisFlagChanged(uint8_t oldFlags);
    void SetPredictedPower(POWER_TYPE powerType, int32_t value);
    void SetSheatheState(WEAPONMODE weaponMode, BOOL instant, BOOL noSend);
    void UpdateClientStandState(UNITSTANDSTATE standState);
    void UpdateModelScale(const CreatureModelDataRec* modelRec);
    void UpdateScriptRegistration();
    void UpdateUnitNameColor();
    void UpdateBreathState(uint32_t time);
    void UpdateModelTint(uint32_t time);
    void CreateRipple(uint32_t trigger);
    void SmoothFacingAngle(float facing);
    void RotateWheels();
    BOOL CanPlayTurnAnim();
    BOOL CanPlayEmoteAnim();
    void UpdateDelayedSpellVisualKits();
    void PlayFallLandAnimation(uint32_t oldFlags, int32_t jumping);
    void HandleEnvironmentDamage(ENVIRONMENTAL_DAMAGE_TYPE type, int32_t damage, int32_t absorbed, int32_t resisted);
    bool CheckSelfResurrect();
    BOOL ChooseDeathAnim(uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseSpellVisualKitAnim(uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseCombatAnim(uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseShuffleAnim(uint32_t selectionMask, uint32_t* anim);
    BOOL ChooseStandStateAnim(uint32_t selectionMask, uint32_t* anim);
    BOOL HasAnim466();
    int32_t GetSpellVisualKitAnim(uint32_t* anim, SpellVisualKitRec::KIT_FLAGS* kitFlags);
    uint32_t ResolveAnimForModel(uint32_t animId, CM2Model* model);
    void ClearLockedTarget();
    void PlayDeathAnimation(BOOL force);
    static UNIT_REACTION UnitReaction(int32_t factionTemplate, const CGUnit_C* unit);
    bool IsFriendly(const CGUnit_C* unit) const;
    bool IsHatedTowards(const CGUnit_C* unit) const;
    uint64_t GetComboPointTarget() const;
    bool IsVehiclePassengerSeated() const;
    const VehicleSeatRec* GetPassengerSeatRec() const;
    void UpdateWeaponTrails(const uint32_t* color, uint32_t duration);
    int32_t ApplyAttachmentAnimOverride(const M2BoneSequenceInfo* mount, const M2BoneSequenceInfo* base, const M2BoneSequenceInfo* torso, BOOL hasTorso, M2BoneSequenceInfo* mountOut, M2BoneSequenceInfo* baseOut, M2BoneSequenceInfo* torsoOut, int32_t* keepBase, int32_t* keepTorso);
    void ProcessAnimationEvent(M2BoneSequenceInfo* slot, uint32_t currentAnim, int32_t torso, uint32_t previousAnim, int32_t blend, BOOL keepVariation);
    BOOL ShouldSplitTorsoAnimation(uint32_t animId, uint32_t currentAnim);
    void UpdateHandItemAnimEffects(bool force);
    void ShowHandItemSpellEffects(BOOL show, BOOL force);
    void SetHandItemSpellEffectsVisible(BOOL visible);
    void PropagateSmoothFacing(float facing);
    static int32_t UpdateObjectNameStringForUnit(CGUnit_C* unit, int32_t flags, char* buffer, uint32_t size, BOOL resolveMirrorImage);
    void RenderAutoTrackCursor();
    void UpdateChannelEffects();
    void CreateOrDestroyObjectEffectManager();
    void UpdateBaseAnimation(uint32_t playbackFlags, int32_t flags);
    void UpdatePartyMemberPetState();
    void ExecuteClientControlUpdate(WOWGUID guid, uint8_t state);
    UNIT_REACTION UnitReaction(const CGUnit_C* unit) const;
    float GetPlayerDiscount(const CGUnit_C* unit) const;
    void SetAttacking(WOWGUID guid);
    void UpdateObjectEffectMovementStates();
    void DestroyUnitMount(int32_t doNotUpdateAnim);
    void SetMountModel(CM2Model* model);
    void OnDeathAnimate();
    void ReadLootList(CDataStore* msg);
    void RemoveLootEffect();
    void DropTargetOnDeath();
    void ClearTrackingTarget(bool faceTarget, bool stopMovement);
    void HandleTracking(float drunkness, float turnOffset);
    void OnSetPitchLocal(uint32_t eventTime, float pitch);
    void OnPitchToAngleLocal(uint32_t eventTime, float pitch);
    void OnTurnToAngleLocal(uint32_t eventTime, float facing);
    void OnSetRawFacingLocal(uint32_t eventTime, float facing);
    void UpdatePetReaction();
    void ClearThreatList();
    bool IsDuelingWith(CGUnit_C* unit);
    void PlayEmoteAnimation(uint32_t emote);
    int32_t OnMoveEvent(NETMESSAGE msgId, uint32_t eventTime, CDataStore* msg);
    int32_t OnSpeedChangeEvent(NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    int32_t OnMoveModePacket(uint32_t time, NETMESSAGE msgId, CDataStore* msg);
    int32_t OnSplineMoveEffectPacket(NETMESSAGE msgId);
    int32_t OnSplineSpeedChange(NETMESSAGE msgId, float value);
    int32_t OnMoveUnRoot(uint32_t time, const CMovementStatus& status);
    int32_t OnUnitMoveEvent(uint32_t time, const CMovementStatus& status);
    int32_t OnKnockBack(uint32_t time, const CMovementStatus& status, CDataStore* msg);
    void OnKnockBackLocal(uint32_t time, uint32_t ackCounter, CDataStore* msg);
    void OnMovementInitiated(bool clearTracking, bool keepLoot);
    int32_t SendMovementUpdate(uint32_t messageId);
    static void SetActiveMover(uint64_t guid);
    static void StartMissileTrajectoryTargeting(CGUnit_C* unit, const VehicleRec* vehicleRec);
    int32_t VehiclePassengerStartWaitingForVehicleTransitionAnim(uint64_t transport, uint8_t seat);
    /** The sounds it holds, made when it is about to play one through a handle. */
    UnitSound& MakeSound();
    /** Frees the box of its sounds once no handle holds one. Called after each use and once a frame it is drawn. */
    void ReleaseSoundIfSilent();
    void ClearAttackRound();
    /** Its last round as an attacker; one that names nobody when none waits. */
    const ATTACKROUNDINFO& AttackRound() const {
        return this->m_attackRound ? this->m_attackRound->m_round : s_noAttackRound;
    }
    ATTACKROUNDINFO& MakeAttackRound();
    void ReleaseAttackRoundIfOver();
    static const ATTACKROUNDINFO s_noAttackRound;
    void SetUICastingSpell(int32_t spellId, const WOWGUID& target, int32_t castTime);
    void SetUIChannelSpell(int32_t spellId, int32_t duration);
    bool SetTrackingTarget(const WOWGUID& target, int32_t type);
    void ClearCastingSpell(int32_t spellId, bool clearChannel, bool fullClear);
    void AttachPrecastMissileModel(const SpellVisualRec* visual, uint8_t castCount);
    void SpellInterrupted(uint8_t castCount, int32_t spellId);
    void ResetUICastingSpell();
    void OnKeyBoneAnimEnd(CM2Model* model, uint32_t boneId, uint32_t sequenceId);
    int32_t OnAttackIconPressed(WOWGUID target, BOOL useGiven);
    int32_t VerifyAttackIconPressed(WOWGUID* target, BOOL useGiven, int32_t checkRange, bool autoTarget, bool showErrors);
    void MakeAuras();
    /** The cast and the channel the unit shows; all zero while it shows neither. Not to be kept across a call that may end them. */
    const UnitCast& Cast() const {
        return this->m_cast ? *this->m_cast : s_noCast;
    }
    UnitCast& MakeCast();
    void ReleaseCastIfIdle();
    static const UnitCast s_noCast;
    const AuraData& AuraAt(uint32_t index) const;
    void AddAuraSlot(uint8_t slot);
    void SortAuras();
    void ReleaseAurasBySpell(int32_t spellId);
    void PlayParryAnimation();
    void HandleAnimEvent(uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time);
    void HandleCombatAnimEvent(uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time);
    void PlayEmoteSound(int32_t soundKitId, bool checkCVars, int32_t fileIndex);
    void PlayRangedItemPull();
    void ShakeCameraOnHit();
    void TriggerDamageFeedback();
    void CreateProceduralEffect(const SpellRec* spell, const SpellVisualRec* visual, const SpellVisualKitRec* kit, int32_t expireTime, uint32_t flags, WOWGUID guid);
    void PlaySpellVisualKit_PlayAnims(const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, BOOL playAnim, BOOL harmful, WOWGUID guid, uint32_t effectFadeTime, const SpellVisualRec* visual, uint32_t effectFlags, BOOL hasEffect) override;
    void PlaySpellVisualKit_HandleWeapons(const SpellRec* spell, const SpellVisualKitRec* kit, const C3Vector* position, WOWGUID guid, uint32_t fadeTime, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), BOOL* hasEffect) override;
    BOOL PlaySpellVisualKit_DelayLightningEffects(const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, WOWGUID guid, BOOL playAnim, BOOL harmful, BOOL skipBeamWait, int32_t lightningAttachment, uint32_t unusedFlags, const SpellVisualRec* visual) override;
    void HandleSpellEventSound();
    BOOL IsHostileCritter();
    float GetSpellChanceToCrit() const;
    void InsertSortedAura(uint32_t list, uint32_t auraIndex, int32_t position);
    uint32_t GetSortedAuraSlot(int32_t index, const char* name, const char* rank, uint32_t filter);
    void OnAuraAdded(uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId);
    void OnAuraRemoved(uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId);
    bool IsPlayingWeaponAnim() const;
    void SetSheatheStateInstant();
    void SetSheatheStateAnimate();
    int32_t SheatheHandItem(uint32_t hand, int32_t sheathe);
    BOOL ShowRangedWeapon(bool sheathed, bool* rightHand);
    int32_t UnsheatheRightWeapon();
    int32_t UnsheatheLeftWeapon();
    void AnimEndHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time);
    void MountAnimEndHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time);
    void OnBaseAnimEnd(CM2Model* model, uint32_t boneId, uint32_t sequenceId);
    void ExchangeSheathedWeapon(const C3Vector* position, uint32_t hand, uint32_t flag);
    int32_t GetPrecastStartAnim();
    static void BowModelLoaded(CM2Model* model, void* arg);
    void PlayWoundAnimKit(int32_t crit);
    UnitBloodRec* GetBloodRecord();
    void ModifyPredictedPower(POWER_TYPE powerType, int32_t delta);
    void AddWorldText(const WOWGUID& source, MISS_REASON reason, const SpellRec* spell, bool periodic);
    void AddWorldHealingText(const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, int32_t unused6);
    void AddWorldHonorGainText(int32_t honor, int32_t pvpRank, const char* victimName);
    void PlayCombatSpellMissEffects(uint32_t reason, const WOWGUID& source);
    void CreateMissile(const SpellCastTargetPoint* point, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay);
    void CreateMissile(const TSStackArray<SpellCastTargetPoint>* points, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay);
    CM2Model* CreateItemModel(uint32_t displayId, uint32_t inventoryType, float* scale);
    CM2Model* CreateItemModel(uint32_t hand, float* scale);
    void CreateMissile(const WOWGUID* target, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, int32_t hit, MISS_REASON missReason, MISS_REASON reflectResult, const SpellVisualRec* rec, int32_t spellId, const TSStackArray<WOWGUID>* targets, const TSStackArray<MISS_REASON>* missReasons, const TSStackArray<MISS_REASON>* reflectResults, uint32_t delay);
    inline void DeleteMissiles(); // (inferred)
    void OnAuraUpdate(CDataStore* msg, bool updateAll);
    void OnAttackStop(uint64_t previousTarget, int32_t nowDead);
    void PlayAttackerRound(const ATTACKROUNDINFO& info);
    void PlayVictimRound(const ATTACKROUNDINFO& info);
    void PlayVictimWorldFeedback(const ATTACKROUNDINFO& info);
    void OnMonsterMove(CDataStore* msg, NETMESSAGE msgId, uint64_t transport, uint8_t seat, int32_t flush);
    void FaceTarget(const WOWGUID& target, int32_t flush);
    int32_t DeferVehicleTransitionSpline(CDataStore* msg, uint64_t transport, uint8_t seat);
    int32_t VehiclePassengerShouldWaitForVehicleTransitionAnim(uint64_t transport, uint8_t seat) const;
    void AddWorldDamageText(const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, bool periodic, bool spellColor);
    void UpdateSpellCastBars(uint32_t time);
    void OnChannelUpdate(int32_t remaining);
    void ClearUIChannel();
    void RemoveChannelEffects(int32_t spellId);
    void DelayCast(int32_t delay);
    void SetUICastingDirect(int32_t spellId, const WOWGUID& target, uint32_t start, uint32_t end);
    void SetUIChannelDirect(int32_t spellId, uint32_t start, uint32_t end);
    void UpdateChainTargets(const TSStackArray<WOWGUID>& targets, int32_t spellId);
    void FillPartyMemberPetState(CGPartyPetState* state);
    void TrackingStopMove(uint32_t time);
    bool CanMoveTo(int32_t action, const C3Vector& position);
    bool GetInteractDistanceOfAction(int32_t action, const WOWGUID& guid, float* distance);
    bool IsValidFollowTarget(CGUnit_C* unit);
    void HandleTrackingMoveThreshold();
    void TrackingStartMove(uint32_t time);
    void TrackingSetPitch(uint32_t time, float pitch);
    void TrackingSetTurn(uint32_t time, float facing);
    bool HandleTrackingPitch(float targetZ, float z, float pitch, float maxStep, uint32_t time, bool* overshoot);
    bool HandleTrackingFacing(float facing, float maxTurn, uint32_t time);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug features (Unit_C_Debug.cpp), stripped from the 3.3.5 release build.
    int32_t GetDebugStateInfo(ATTACKROUNDINFO* info);
    void DebugPathingPreAnimate();
    void RenderDebugPathing();
    void SetDebugHitRolls(const ATTACKROUNDINFO& info);
#endif

    protected:
    void ClearWeaponTrailHandles();
    const CreatureSoundDataRec* GetMountSoundDataRec() const;
    BOOL IsSplashing(const C3Vector& position) const;
    void GetFootprintInfo(int32_t* textureId, float* size) const;
    void GetSwimMatrix(C44Matrix& matrix) const;
    void PlayFidgetSound(uint32_t fidgetNumber);
    void HandlePlayStandSound(uint32_t eventId, int32_t unused3);
    void HandleFootfallAnimEvent(const C3Vector& position);
    void RefreshDataPointers();
    void ProcessEmoteQueue();
    uint32_t ChooseAnimation(uint32_t selectionMask, uint32_t* playbackFlags, BOOL* usedDefault);
    int32_t OnTurnStart(uint32_t eventTime, const CMovementStatus& update, int32_t left);
    int32_t OnPitchStart(uint32_t eventTime, const CMovementStatus& update, int32_t up);
    void OnTeleportAck(uint32_t time, uint32_t ackCounter, CDataStore* msg);
    void FootstepAnimEventHit(const C3Vector* position, int32_t left);
    void AddAuraEffect(uint32_t index, const SpellRec* spell);
    void RemoveAuraEffect(uint32_t index, const SpellRec* spell);
    void ShowBloodSpurt(const WOWGUID& attacker, int32_t large);
    const CreatureSoundDataRec* GetSoundData() const;
    void PlayBaseAnimation(uint32_t animId, int32_t playbackFlags);
};

void CreatureQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
UNIT_REACTION FactionTemplateReaction(const FactionTemplateRec* faction, const FactionTemplateRec* other);
BOOL Packet_SMSG_MULTIPLE_PACKETS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_UNKNOWN_1240(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_PET_DISMISS_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_MOUNTSPECIAL_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
float CopySign(float value, float sign);
int32_t AnimTierChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t TargetChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t HoverHeightChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t AuraStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t ChannelSpellOrObjectChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t DisplayIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t DynamicFlagsChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t EmoteStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t MountDisplayIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t NPCFlagsHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t PetNameChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t PetNumberChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitScaleUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t SheatheStateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t StandStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitCharmedUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitDisplayPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitFactionUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitFlag2UpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitHealthUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitLevelUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitMaxPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitModeUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitPvPFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t UnitVisFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
int32_t VirtualItemIDMirrorHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
BOOL Packet_AuraUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_MoveMode(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_MSG_MOVE_TIME_SKIPPED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_AI_REACTION(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_CANCEL_AUTO_REPEAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_CLIENT_CONTROL_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_COMPRESSED_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_DISMOUNT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_FLIGHT_SPLINE_SYNC(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_FORCE_DISPLAY_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_HEALTH_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_LOOT_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_MIRRORIMAGE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_MULTIPLE_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_PET_ACTION_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_PLAYER_VEHICLE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_POWER_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_PRE_RESURRECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_STANDSTATE_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_THREAT_CLEAR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_THREAT_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SplineMoveEffect(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SplineSpeedChange(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_ThreatUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

extern int32_t g_environmentalDamageVisualKits[ENVIRONMENTAL_DAMAGE_TYPE::NUM_ENVIRONMENTAL_DAMAGE_TYPES];
int32_t GetAnimBehaviorId(uint32_t animId);
BOOL IsBirthAnim(uint32_t animId);
BOOL IsSubmergedDeathAnim(uint32_t animId);
BOOL IsCorpseAnim(uint32_t animId);
BOOL IsAirborneAnim(uint32_t animId);
BOOL IsDyingAnim(uint32_t animId);
BOOL IsSpecialIdleAnim(uint32_t animId);
BOOL IsDeadOrDyingAnim(uint32_t animId);
BOOL IsEmoteAnim(uint32_t animId);
BOOL IsSpellCastAnim(uint32_t animId);
BOOL IsThrownWeaponAnim(uint32_t animId);
BOOL IsBowAnim(uint32_t animId);
BOOL IsRifleAnim(uint32_t animId);
BOOL IsMeleeAttackAnim(uint32_t animId);
BOOL IsUnarmedAnim(uint32_t animId);
void ApplyKitAnimFlags(SpellVisualKitRec::KIT_FLAGS kitFlags, uint32_t* playbackFlags);
BOOL IsFullBodyAnim(uint32_t animId);
BOOL IsLocomotionAnimId(uint32_t animId);
BOOL IsMeleeOrReadyAnim(uint32_t animId);
BOOL IsSpellCastOrPrecastAnim(uint32_t animId);
BOOL IsSpellPrecastAnim(uint32_t animId);
BOOL IsUpperBodyAnim(uint32_t animId);
BOOL IsWeaponReadyAnim(uint32_t animId);
BOOL IsWeaponSpecialAnim(uint32_t animId);
BOOL IsJumpAnim(uint32_t animId);
BOOL IsJumpLandAnim(uint32_t animId);
BOOL IsFishingAnim(uint32_t animId);
BOOL IsRangedWeaponAnim(uint32_t animId);

namespace AnimationData {
    int32_t FindIdByBehaviorAndTier(uint32_t behavior, int32_t tier, uint32_t* anim);
}

class CAnimKitManager {
    public:
    uint32_t unknown_0000;
    uint8_t unknown_0004[2944];
    uint32_t unknown_0B84;
};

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

void NameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
float CalculateFacingTo(const C3Vector* from, const C3Vector* to);

void WeaponTrailsInitialize();

const char* GetObjectNameFromGuid(const WOWGUID& guid);
void WriteMovementPacket(CGUnit_C* unit, uint32_t msgId, CDataStore* msg, int32_t include);

int32_t CreatureSoundDataGetFidgetSound(const CreatureSoundDataRec* rec, uint32_t index);
float CreatureSoundDataGetFidgetDelayMin(const CreatureSoundDataRec* rec);
float CreatureSoundDataGetFidgetDelayMax(const CreatureSoundDataRec* rec);

int32_t MissileTrajectoryObjectCallback(void* param, uint32_t flags, uint64_t param64, uintptr_t param32);
