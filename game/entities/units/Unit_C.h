#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/base/Types.h"
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/models/M2Model.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/Combat.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitThreats.h"
#include "game/entities/units/UnitTint.h"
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


enum EMOTE_FLAGS : int32_t;
class CGPlayer_C;
class CGWorldFrame;
class CGPartyPetState;
class CGChatBubbleFrame;
class GameObject;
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
class Corpse;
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
struct CreatureDisplayRow;
struct CreatureModelRow;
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

struct QUESTGIVEREMOTEQUEUE {
    uint32_t m_count;
    QUESTGIVEREMOTENODE* m_nodes;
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

inline const UnitBehaviour& Unit::Behaviour() const {
    return static_cast<const UnitBehaviour&>(*this->m_object->m_behaviour);
}

/** What is done with units and asked of them. A `unit` is one that is there. */
namespace Units {
    // ---- The life of a unit, as the object manager and the constructor of a player call it.

    void Born(CGObject_C* object, const CClientObjCreate& create);
    /** Before the destructor of the object: what the client keeps of the unit goes. */
    void Dying(Unit unit);

    // What a unit shows of what it has not.
    extern const UnitMount s_noMount;
    extern const UnitEffects s_noEffects;
    extern const ATTACKROUNDINFO s_noAttackRound;
    extern const UnitCast s_noCast;

    // UpdateAmmoModel request marker: infer AMMO/THROWN from the ranged item.
    constexpr uint32_t AUTO_AMMO_INVENTORY_TYPE = 30;
    int32_t InitializeExtendedDisplay(Unit unit, CGPlayer_C* player, BOOL hasDisplayInfo);
    void ApplyComponentItemsFromEffects(Unit unit);
    void AddHandItem(Unit unit, int32_t hand);
    void ClearWeaponTrail(Unit unit, int32_t hand);
    BOOL IsPlayingUnarmedAnim(Unit unit);
    float GetMeleeChanceToCrit(Unit unit);
    float GetHealthRegenRateFromSpirit(Unit unit);
    float GetManaRegenRateFromSpirit(Unit unit);
    Unit GetVehicleUnit(Unit unit);
    void SetWeaponTrail(Unit unit, CM2Model* model, uint32_t hand);
    void InitActiveMover(const WOWGUID& guid);
    void VehiclePassengerUpdateWorldCameraState(Unit unit, VehicleRec* vehicleRec, VehicleSeatRec* seatRec, uint32_t startTime, uint32_t endTime);
    void VehiclePassengerUpdateWorldCameraStateInstantly(Unit unit);
    int32_t ClampRawAngleToLegalFacingRange(Unit unit, float& angle);
    void UpdateMissileTrajectoryTargeting();
    void AuraVisionUpdated(Unit unit, uint8_t vision);
    bool IsSpellKnown(Unit unit, int32_t spellId);
    bool IsSpellSuperceded(Unit unit, int32_t spellId);
    void SetLocalClientControl(Unit unit, bool control);
    void Initialize();
    void Shutdown();
    void PostShutdown();
    BOOL HandleMonsterMovePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    BOOL HandleMovementPacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    BOOL HandleSpeedChangePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    void RegisterMirrorHandlers();
    void UnregisterMirrorHandlers();
    extern BOOL s_initialized;
    void StopMissileTrajectoryTargeting();
    void RenderMissileTrajectoryTargetingTexture();
    void UnitNameplatesReposition(CGWorldFrame* worldFrame);
    void UpdateAllSmoothFacing();
    void ClearNamePlateFocus();
    void SetNamePlateFocus(const C2Vector& position);
    void NamePlateClearAll();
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

    extern WOWGUID s_activeMover;
    extern uint32_t s_trackingType;
    extern float s_trackingFacing;
    extern uint32_t s_namePlateFlags; // NAMEPLATE_FLAGS
    extern uint32_t s_missileTrajectoryTargetingSpell;
    extern uint32_t s_pitchMissileTrajectoryTargetingNextFrame;
    extern CVar* s_showFootPrintParticles;
    extern CVar* s_cvPathingDistTolerance;
    extern const uint32_t s_impactTypes[4];
    extern C3Vector s_trackingPosition;
    extern float s_trackingDirection;
    extern VehicleSeatRec* s_vehiclePassengerCameraSeat;
    extern VehicleRec* s_vehiclePassengerCameraVehicle;
    extern uint32_t s_vehiclePassengerCameraActive;
    extern int32_t s_dismountSoundKitId;
    extern WOWGUID s_lastNPCSoundGUID;
    extern uint32_t s_flightStatusTime;
    extern CMapEntity* s_trajectoryWorldObjects[2];
    extern CM2Model* s_trajectoryModels[2];
    extern C3Vector* s_trajectoryPoints;
    extern WOWGUID s_deferredClientControlUpdateGUID;
    extern uint8_t s_deferredClientControlUpdateState;
    void SetDeferredClientControl(WOWGUID guid, uint8_t state);
    extern float s_unknown_CA11D0;
    extern uint32_t s_trackingStuckCount;
    extern WOWGUID s_trackingGUID;
    extern uint32_t s_trackingFlags; // TRACKING_FLAGS
    extern CGNamePlateFrame* s_namePlateFocus;

    const char* GetDisplayClassNameFromRecord(const ChrClassesRec* rec, int32_t sex, int32_t* displaySex);
    const char* GetDisplayRaceNameFromRecord(const ChrRacesRec* rec, int32_t sex, int32_t* displaySex);
    const char* GetDisplayClassName(Unit unit, const NameCache* name);
    const char* GetDisplayRaceName(Unit unit, const NameCache* name);
    const char* GetDisplayRaceName(Unit unit, const NameCache* name, int32_t* displaySex);
    const char* GetDisplayClassName(Unit unit, const NameCache* name, int32_t* displaySex);
    int32_t GetDisplayRaceGender(Unit unit, const NameCache* name);
    int32_t GetDisplayClassGender(Unit unit, const NameCache* name);
    void ClientInitialize();
    void NamePlateSetResortAll(bool enable);
    void NamePlateUpdateLevels(bool enable);
    void NamePlateUpdateColor(bool enable);
    uint32_t GetTrackingType();
    float GetTrackingTurn();
    void PitchMissileTrajectoryTargetingNextFrame();
    void SetMissileTrajectoryTargetingSpell(uint32_t spellId);
    int32_t GetRecordForTitle(int32_t maskId);
    BOOL UnitCanGossip(Unit unit);
    BOOL IsTwoHanded(const CGUnitVirtualItem* item);
    bool FactionHasReputation(int32_t factionId);
    BOOL MaybeDeferTeleport(const WOWGUID* transport);
    void VehiclePassengerInitWorldCameraState();
    bool IsSpellAllowedInArena(const SpellRec* spell);
    void ApplyGuildTabard(int32_t guildId, const WOWGUID& guid, void* param, bool apply);
    WEAPONMODE ResolveSheathState(WEAPONMODE weaponMode, const CGUnitVirtualItem* mainHand, const CGUnitVirtualItem* offHand);
    bool IsAreaInAreaGroup(int32_t areaId, int32_t areaGroupId, int32_t* checked);
    float ComputeTrackingElevationAngle(const C3Vector& position, const C3Vector& target);
    void InitMissileTrajectorySystem();
    void ShutdownMissileTrajectorySystem();
    void UpdateVehicleUISliders(Unit unit, const VehicleRec* vehicleRec);
    void AnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    void MountAnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param);


    int32_t GetQuestGreenRange(Unit unit);
    float GetPowerRegenBase(POWER_TYPE powerType, uint8_t inCombat);
    C3Vector GetVelocity(Unit unit);
    bool CanSwim(Unit unit);
    BOOL CanPlayEmote(Unit unit, EMOTE_FLAGS emoteFlags, int32_t targeted, int32_t* standUp);
    void GetResistanceAndBuffs(Unit unit, int32_t school, int32_t* baseValue, int32_t* total, int32_t* effective, int32_t* positive, int32_t* negative);
    const WOWGUID* GetOwnerGUID(Unit unit);
    uint32_t GetMaxHealth(Unit unit);
    bool HasCreator(Unit unit);
    bool HasSummoner(Unit unit);
    bool IsPossessedBy(Unit unit, const WOWGUID& guid);
    bool IsCharmed(Unit unit);
    bool IsSitting(Unit unit);
    bool IsGuildMaster(Unit unit);
    int32_t GetSpellCostModifier(Unit unit, int32_t schoolMask);
    float GetSpellCostMultiplier(Unit unit, int32_t schoolMask);
    float GetMeleeRange(Unit unit, Unit target);
    int32_t GetEffectiveStat(Unit unit, int32_t statNumber);
    BOOL HasAuraState(Unit unit, int32_t state);
    BOOL IsOnFlyingSpline(Unit unit);
    BOOL IsOnSpline(Unit unit);
    BOOL IsSplineMover(Unit unit);
    bool IsStunned(Unit unit);
    BOOL IsJumping(Unit unit);
    BOOL CanMove(Unit unit);
    float GetPowerRegen(Unit unit, POWER_TYPE powerType, bool inCombat);

    inline uint32_t GetVirtualItemDisplayID(Unit unit, VIRTUAL_MONSTER_SLOT slot) {
        return unit.Behaviour().m_getVirtualItemDisplayID(*unit, slot);
    }
    inline UNITSTANDSTATE GetClientStandState(Unit unit) {
        return unit.Behaviour().m_getClientStandState(*unit);
    }
    inline int32_t GetSpellRank(Unit unit, const SpellRec* spell) {
        return unit.Behaviour().m_getSpellRank(*unit, spell);
    }
    inline int32_t GetSpellCastingTime(Unit unit, const SpellRec* spell) {
        return unit.Behaviour().m_getSpellCastingTime(*unit, spell);
    }
    inline void GetDefenseSkillRank(Unit unit, int32_t& rank, int32_t& bonus) {
        unit.Behaviour().m_getDefenseSkillRank(*unit, rank, bonus);
    }
    inline void GetAttackSkillRank(Unit unit, int32_t hand, int32_t& rank, int32_t& bonus) {
        unit.Behaviour().m_getAttackSkillRank(*unit, hand, rank, bonus);
    }
    inline const CGUnitVirtualItem* GetVirtualItem(Unit unit, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) {
        return unit.Behaviour().m_getVirtualItem(*unit, slot, ignoreDisarm);
    }
    inline int32_t GetVirtualItemDisplayRec(Unit unit, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) {
        return unit.Behaviour().m_getVirtualItemDisplayRec(*unit, slot, rec);
    }
    inline bool IsDeadOrGhost(Unit unit) {
        return unit.Behaviour().m_isDeadOrGhost(*unit);
    }
    inline void GetAFKText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getAFKText(*unit, buffer, size);
    }
    inline void GetDNDText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getDNDText(*unit, buffer, size);
    }
    inline void GetGMText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getGMText(*unit, buffer, size);
    }
    inline void GetDevText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getDevText(*unit, buffer, size);
    }
    inline const CGUnitVirtualItem* GetDefendingItem(Unit unit) {
        return unit.Behaviour().m_getDefendingItem(*unit);
    }
    inline void PlayUnitSound(Unit unit, UNITSOUNDTYPE soundType, BOOL force) {
        unit.Behaviour().m_playUnitSound(*unit, soundType, force);
    }
    inline uint32_t GetImpactType(Unit unit) {
        return unit.Behaviour().m_getImpactType(*unit);
    }
    inline void PlayFoleySound(Unit unit) {
        unit.Behaviour().m_playFoleySound(*unit);
    }
    void GetRangedAttackSkillRank(Unit unit, int32_t& rank, int32_t& bonus);
    double GetHealthModifier(Unit unit);
    double GetPowerModifier(Unit unit);
    float GetPitch(Unit unit);

    VehicleRec* GetVehicleRec(Unit unit);

    inline bool IsVehicle(Unit unit) {
        return Units::GetVehicleRec(unit) != nullptr;
    }

    inline CM2Model* GetCharacterModel(Unit unit) {
        return unit->m_worldModel;
    }

    void OnReceiveMirrorImageDataFromServer(Unit unit, CDataStore* msg);

    bool IsActivePlayer(Unit unit);
    void DestroyVehicleData(Unit unit, int32_t removePassengers);
    void SignalPlayerLosesVehicleDataEvent(Unit unit);
    void OnDeath(Unit unit);
    void PostInit(Unit unit, uint32_t time, const CClientObjCreate& create, bool reenable);
    void SetClientInitData(Unit unit, const CClientObjCreate& create, bool activeMover);
    void SetUpdateInfo(Unit unit, const CClientMoveUpdate& update, int32_t activeMover);
    BOOL IsActiveMover(Unit unit);
    float GetDistanceToPos(Unit unit, const C3Vector& pos);
    uint32_t GetAuraCount(Unit unit);
    int32_t GetAuraSpellId(Unit unit, uint32_t index);
    BOOL IsMounted(Unit unit);
    void UpdateFloodsafeMoveEvents(Unit unit, uint32_t time);
    void PostAnimate(Unit unit, CGWorldFrame* worldFrame);
    AuraData* GetAura(Unit unit, uint32_t index);
    uint8_t GetAuraFlags(Unit unit, uint32_t index);
    uint8_t GetAuraLevel(Unit unit, uint32_t index);
    uint8_t GetAuraStackCount(Unit unit, uint32_t index);
    BOOL IsControllable(Unit unit);
    VehicleSeatRec* GetVehicleSeatRec(Unit unit, uint8_t seat);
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
    bool IsLocalClientControlled(Unit unit);
    void FreeComponent(Unit unit);
    uint32_t GetCombatReadyAnim(Unit unit);
    BOOL ChooseRangedLoadAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    void RemoveMountModel(Unit unit);
    void RotateFacing(Unit unit, float delta);
    uint32_t GetCreatureFamily(Unit unit);
    void SaveChainSpellLocation(Unit unit, const C3Vector* location);
    void StartMountTransition(Unit unit, const MountTransitionObject* transition, CEffect* effect);
    void StopMountTransition(Unit unit);
    bool IsStandStateSplitBody(Unit unit);
    const char* GetPortraitTextureName(Unit unit);
    uint32_t GetPortraitDisplayId(Unit unit);
    void SetAnimEventPosition(Unit unit, const C3Vector* position);
    void SetCastingSpell(Unit unit, uint8_t castCount, int32_t spellId);
    void SetCastSchoolImmunities(Unit unit, int32_t immunities);
    void SetCastImmunities(Unit unit, int32_t immunities);
    void SetCastingAutoRepeat(Unit unit, bool enable);
    void SetCastingAnim(Unit unit, bool enable);
    void PlayAnimationOfVisual(Unit unit, uint32_t animId, bool keep);
    bool IsBossMob(Unit unit);
    bool IsLinkAll(Unit unit);
    bool HasNoShadowBlob(Unit unit);
    bool ShowFactionTooltip(Unit unit);
    bool IsTreatAsRaidUnit(Unit unit);
    bool IsForceGossip(Unit unit);
    bool CanInteractWhileDead(Unit unit);
    bool IsTracked(Unit unit);
    bool CanInteract(Unit unit, GameObject gameObject);
    void OnFlagChangedActivePlayer(Unit unit, uint32_t oldFlags, uint32_t changed);
    uint32_t GetSkinningType(Unit unit);
    void GetCursorFile(Unit unit, int32_t unable, char* buffer, uint32_t size);
    bool MountedCombatAllowed(Unit unit);
    bool CanAidPlayers(Unit unit);
    uint64_t GetLooter(Unit unit);
    uint64_t GetMasterLooter(Unit unit);
    void InitWheels(Unit unit);
    int32_t GetPredictedHealth(Unit unit);
    void SetPredictedHealth(Unit unit, int32_t health);
    float GetMaxCameraHeight(Unit unit);
    CREATURE_CLASSIFICATION GetCreatureClassification(Unit unit);
    BOOL IsDeepInLiquid(Unit unit);
    bool DoNotLogDeath(Unit unit);
    Unit GetControllingPlayer(Unit unit);
    BOOL IsDisarmed(Unit unit, int32_t hand);
    const char* GetUnitTitle(Unit unit);
    BOOL HasBakedNpcTexture(Unit unit);
    uint32_t GetDisplayRace(Unit unit);
    UNIT_SEX GetDisplaySex(Unit unit);
    uint32_t GetShapeshiftForm(Unit unit);
    BOOL IsInMelee(Unit unit);
    BOOL IsInCombat(Unit unit);
    void UnRootEffects(Unit unit);
    uint64_t GetCreatorGuid(Unit unit);
    bool CanGainXP(Unit unit);
    BOOL IsPVPLeader(Unit unit);
    uint32_t GetBasePowerForType(Unit unit, POWER_TYPE powerType);
    uint32_t GetCanFly(Unit unit);
    BOOL IsInMeleeRange(Unit unit, Unit target);
    bool IsClientControlled(Unit unit);
    void OnCollideFallReset(Unit unit, uint32_t time);
    int32_t OnCollideFallLandNotify(Unit unit, uint32_t time, uint32_t oldFlags, uint32_t oldFlags2, int32_t jumping);
    void SendSplineDone(Unit unit, uint32_t time, uint32_t splineId);
    void RequestMirrorImageData(Unit unit);
    BOOL ChooseSpecialIdleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL ChooseEmoteAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    uint32_t GetCurrentTorsoAnimId(Unit unit);
    uint32_t GetCurrentBaseAnimId(Unit unit);
    uint32_t GetCurrentMountAnimId(Unit unit);
    void GetCurrentAnimationInfo(Unit unit, M2BoneSequenceInfo* mount, M2BoneSequenceInfo* base, M2BoneSequenceInfo* torso, BOOL keepFinished);
    int32_t FindDefaultAnimForTier(Unit unit, int32_t tier, uint32_t* anim);
    const CreatureModelRow* GetModelData(Unit unit);
    BOOL CanBeLooted(Unit unit, uint32_t time);
    void ModifyPredictedHealth(Unit unit, int32_t delta);
    void InitPredictedPower(Unit unit);
    void SetManaRegenInterrupt(Unit unit);
    BOOL UsesNpcBakedTexture(Unit unit);
    int32_t OverrideAnimForFlying(Unit unit, uint32_t* anim);
    int32_t GetCreatureType(Unit unit);
    PetPersonalityRec* GetPetPersonality(Unit unit);
    BOOL IsControlledByViewer(Unit unit);
    bool CanAttack(Unit unit, Unit other);
    BOOL CanEquipItemsInThisForm(Unit unit);
    uint32_t GetVoiceSex(Unit unit);
    bool IsShapeShifted(Unit unit);
    void PreemptivelyCancelShapeshift(Unit unit);
    void CancelShapeshift(Unit unit);
    bool IsCancelShapeshiftAtFlightMaster(Unit unit);
    BOOL IsAutoTracking(Unit unit);
    bool IsActiveMoverTracking(Unit unit, uint32_t typeMask);
    void TrackingMakeRelativeTo(Unit unit, const C44Matrix* transform, float facing);
    const char* GetFrameScriptText(Unit unit, const char* token, int32_t count);
    const char* GetFrameScriptFormat(Unit unit, const char* token, int32_t count);
    uint64_t GetAuraCaster(Unit unit, uint32_t index);
    void KillCreatureLoopSound(Unit unit);
    bool GetWeaponSwingType(Unit unit, bool offhand, WEAPONSWING_SOUNDTYPES* swingType);
    void PlayStandSound(Unit unit);
    int32_t GetNewNPCSoundCount(Unit unit, int32_t count, int32_t* soundKitId, int32_t* soundIndex);
    void PlayEmoteStateSound(Unit unit, const C3Vector* position);
    SI2_SOUND_GROUP GetUnitSoundKitIndex(Unit unit, UNITSOUNDTYPE soundType);
    void VehiclePassengerOnUninit(Unit unit);
    BOOL HasVehicleTransport(Unit unit);
    BOOL IsSeatedInVehicle(Unit unit);
    uint32_t IsStrafingDisabled(Unit unit);
    uint32_t IsVehicleCurrentlyUnstoppable(Unit unit);
    const CGUnitVirtualItem* GetParryingItem(Unit unit, bool offhand);
    int32_t GetUnitSize(Unit unit);
    const CGUnitVirtualItem* GetAttackingWeapon(Unit unit, COMBATHAND hand, bool requireLoadedModel);
    void StopAttack(Unit unit);
    bool IsInVehicle(Unit unit);
    // INLINED: 4.1 keeps it out of line (Units::IsVehicleExitVoluntary() const).
    inline uint32_t IsVehicleExitVoluntary(Unit unit) {
        return unit.State().m_movement->m_moveFlags2 & MovementFlags2::MOVEFLAG2_VEHICLE_EXIT_VOLUNTARY;
    }
    float GetTorsoAnimProgress(Unit unit);
    void BuildSmoothMatrix(Unit unit, C44Matrix& matrix);
    BOOL IsLooting(Unit unit);
    void ClearPrecastMissileModel(Unit unit, uint8_t castCount);
    uint64_t GetCameraRelativeTo(Unit unit);
    void SetMaxAlpha(Unit unit, float alpha);
    void PlaySplashSound(Unit unit, const C3Vector* position);
    void PlayAISound(Unit unit, int32_t soundKitId);
    void ShowPlayerPVPHonorGained(Unit unit, WOWGUID victim, int32_t rank, int32_t honor);
    void PlayDismountSound(Unit unit);
    void Dismount(Unit unit);
    Unit FindRootVehicle(Unit unit, Unit stop);
    Unit GetRootVehicleUnit(Unit unit);
    void PlayVehicleExitEndAnimation(Unit unit, const VehicleSeatRec* seat, uint32_t anim);
    Unit FindRootVehicleOfPassengerChain(Unit unit, Unit stop);
    BOOL VehiclePassengerIsTransitionAllowed(Unit unit, const VehicleSeatRec* seat, BOOL checkSeat);
    BOOL ShouldUseVehicleSeatExitAnimation(Unit unit, const VehicleSeatRec* seat);
    BOOL IsRunning(Unit unit);
    BOOL ChooseMovementAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    float GetStandHeight(Unit unit);
    C3Vector BuildSmoothPosition(Unit unit);
    C3Vector GetMissileFirePosition(Unit unit);
    void StartProceduralFade(Unit unit, uint8_t alpha, uint32_t type, uint32_t time, uint32_t hold, uint32_t endAlpha);
    bool AnimSuppressesMovement(Unit unit);
    BOOL ChooseSubmergeAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    CAaBox GetStandBox(Unit unit);
    uint32_t GetHappinessIndex(Unit unit);
    bool DoNotPlayWoundAnim(Unit unit);
    void CreateFishingLineEffect(Unit unit);
    BOOL ChooseFallAnim(Unit unit, uint32_t* anim);
    void SaveChainSpellTargets(Unit unit, const TSStackArray<WOWGUID>& targets);
    bool HasAuraBySpellId(Unit unit, int32_t spellId);
    bool HasAuraActive(Unit unit, int32_t spellId);
    int32_t GetAuraIndex(Unit unit, int32_t spellId);
    bool IsVehiclePreventingTurning(Unit unit);
    bool IsAlteredFormTransitionPreventingMovement(Unit unit);
    void SetImpactKitEffect(Unit unit, bool offhand, const ATTACKROUNDINFO* info, const C3Vector* position);
    bool IsPetBarUsed(Unit unit);
    void ConvertVehicleCameraRelativeFacingToTransportRelativeFacing(Unit unit, float& facing);
    void ResetSmoothFacing(Unit unit);
    float GetSmoothFacing(Unit unit);
    void UpdateSmoothFacing(Unit unit, float* facingOffset);
    void ChooseDefaultAnim(Unit unit, uint32_t& anim, BOOL force);
    void UpdateSelectionRadius(Unit unit);
    void OnRemoteMissileTrajectoryCollision(Unit unit, MissileCollisionData* data);
    UNIT_REACTION UnitReaction(Unit unit, Corpse corpse);
    void PlayNPCSound(Unit unit, bool greeting);
    bool CanCurrentFormMount(Unit unit);
    SummonPropertiesRec* GetSummonProperties(Unit unit);
    bool CanTurnWhileCasting(Unit unit);
    void UpdateAmmoModel(Unit unit, uint32_t displayId, uint32_t invType);
    void PlayDeathThud(Unit unit);
    void OnFlightLocal(Unit unit, uint32_t eventTime, int32_t flying);
    void OnMoveStartLocal(Unit unit, uint32_t eventTime, int32_t forward);
    void OnMoveStopLocal(Unit unit, uint32_t eventTime);
    void OnStrafeStartLocal(Unit unit, uint32_t eventTime, int32_t left);
    void OnStrafeStopLocal(Unit unit, uint32_t eventTime);
    void OnTurnStartLocal(Unit unit, uint32_t eventTime, int32_t left);
    void OnTurnStopLocal(Unit unit, uint32_t eventTime);
    void OnPitchStartLocal(Unit unit, uint32_t eventTime, int32_t up);
    void OnPitchStopLocal(Unit unit, uint32_t eventTime);
    void OnAscendDescendStartLocal(Unit unit, uint32_t eventTime, int32_t ascend);
    void OnAscendDescendStopLocal(Unit unit, uint32_t eventTime);
    void OnFallLocal(Unit unit, uint32_t eventTime);
    void ChangeStandState(Unit unit, UNITSTANDSTATE standState);
    void TryJumpOrAscend(Unit unit, uint32_t eventTime);
    int32_t ProcessLocalMoveEvent(Unit unit, uint32_t eventTime, uint32_t msgId, bool send, float value, uint32_t index, uint64_t transport, uint8_t seat);
    int32_t SendMovementUpdate(Unit unit, uint32_t time, uint32_t messageId, float value, uint32_t index, uint64_t transport, uint8_t seat);
    int32_t BuildMovementUpdate(Unit unit, uint32_t time, uint32_t msgId, CDataStore* msg, float value, uint32_t index);
    BOOL IsAllowedToSendMessage(Unit unit, uint32_t msgId);
    void SendTimeSkip(Unit unit, uint32_t skip);
    int32_t HandleFloodsafeTurnEvent(Unit unit, uint32_t time, uint32_t msgId);
    int32_t HandleFloodsafePitchEvent(Unit unit, uint32_t time, uint32_t msgId);
    int32_t FlushFloodsafeMoveEvents(Unit unit, uint32_t time);
    BOOL IsBelowHalfBaseSpeed(Unit unit);
    void CancelRangedMode(Unit unit);
    bool CanAutoInteract(Unit unit);
    BOOL IsLowPrioritySelection(Unit unit, uint32_t time);
    int32_t GetCursorOverride(Unit unit, int32_t unable);
    bool CanAutoUnshift(Unit unit);
    BOOL IsInPartyOrRaid(Unit unit);
    bool CanBeSpellClickedByLocalPlayer(Unit unit, const CGPlayer_C* player);
    bool CanInteractNow(Unit unit, Unit other);
    bool CanAutoStand(Unit unit);
    void SetTrackingDirection(Unit unit, const C3Vector& direction);
    void MoveEventHappened(Unit unit, uint32_t msgId);
    void HandlePendingTrackEvents(Unit unit);
    void ToggleRunModeLocal(Unit unit, uint32_t eventTime);
    bool CanAssist(Unit unit, Corpse corpse);
    void CheckLoopSound(Unit unit);
    C3Vector GetAttachmentPosition(Unit unit, uint32_t attachId, const C3Vector* offset);
    void UpdateAuraEffectMask(Unit unit);
    void UpdateObjectEffectAnimationStates(Unit unit);
    bool HasAuraEffect(Unit unit, SPELL_AURA auraType);
    void CancelOpenStable(Unit unit);
    void RequestRepopOnLanding(Unit unit);
    C3Spline_CatmullRom* GetSpline(Unit unit);
    float GetSplineElapsedTime(Unit unit);
    float GetSplineDuration(Unit unit);
    BOOL HasAttachmentForEffect(Unit unit, uint32_t id, int32_t raw);
    C3Vector GetAttachmentPositionForEffect(Unit unit, uint32_t id, const C3Vector& offset, int32_t raw);
    bool GetFlashColor(Unit unit, uint32_t time, CImVector& color);
    UnitTint& MakeTint(Unit unit);
    /** What the unit keeps of its mount; that of a unit on foot while it has none. Not to be kept across a call that may put it on foot. */
    inline const UnitMount& Mount(Unit unit) {
        return unit.State().m_mount ? *unit.State().m_mount : s_noMount;
    }
    UnitMount& MakeMount(Unit unit);
    void ReleaseMountIfOnFoot(Unit unit);
    void SetMountDisplayId(Unit unit, int32_t displayId);
    void SetMountAnimBehaviorId(Unit unit, int32_t animId);
    void SetMountTransitionSpellId(Unit unit, uint32_t spellId);
    void ReleaseTint(Unit unit);
    BOOL IsFacingUnchangedSinceSent(Unit unit);
    bool ShouldKneelForLoot(Unit unit);
    void SetVehicleExitVoluntary(Unit unit, BOOL enable);
    void VehicleExit(Unit unit);
    void VehiclePrevSeat(Unit unit);
    void VehicleNextSeat(Unit unit);
    int32_t SwitchToVehicleSeat(Unit unit, Unit vehicle, int32_t virtualSeat);
    bool HasDispellableAura(Unit unit, int32_t dispelType, int32_t harmful, bool mechanic, bool steal);
    void CheckVehicleExitOnCast(Unit unit);
    uint8_t GetActivePlayerFieldBytes0(Unit unit);
    bool GetSpellRequiredLevel(Unit unit, int32_t spellId, int32_t* level);
    bool CheckAndReportSpellInhibitFlags(Unit unit, PendingSpellCast* cast, const SpellRec* spell, Item item);
    void CancelShapeshiftForMount(Unit unit);
    void OnDismissControlledVehicleLocal(Unit unit, uint32_t eventTime);
    void SetEmoteQueue(Unit unit, const QUESTGIVEREMOTENODE* list, uint32_t num);
    void PlayEmotes(Unit unit, const QUESTGIVEREMOTEQUEUE& emotes);
    DelayedSpellVisualKit* DelaySpellVisualKit(Unit unit, int32_t spellId, int32_t kitId, SPELL_VISUAL_KIT_TYPE kitType, const C3Vector* position, WOWGUID targetGuid, BOOL playAnim, BOOL harmful, int32_t lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE activationType, int32_t activationTime);
    C3Vector GetGroundNormal(Unit unit);
    bool IsMovingToward(Unit unit, CGObject_C* unitptr);
    BOOL ChooseLootAnim(Unit unit, uint32_t selectionMask, uint32_t* animId);
    void OnChangeSeatsOnControlledVehicleLocal(Unit unit, uint32_t eventTime, WOWGUID transport, uint8_t seat);
    BOOL IsInFrontOfTargetWithGuid(Unit unit, const WOWGUID& guid);
    void UpdateWorldTransform(Unit unit, float elapsed);
    void SetKeyBoneSequenceSpeed(Unit unit, CM2Model* model, uint32_t boneId, float speed, BOOL force);
    void ReleaseEffectsBySpell(Unit unit, int32_t spellId);
    void SetKeyBoneSequence(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, uint32_t variation, uint32_t time, float speed, int32_t blend, int32_t primary, BOOL force);
    BOOL UnsetKeyBoneSequence(Unit unit, CM2Model* model, uint32_t boneId, BOOL blend, BOOL primary, BOOL force);
    void SetBoneSequenceTimeRecursive(Unit unit, CM2Model* model, uint32_t boneId, uint32_t time, BOOL force);
    void UpdateBoneSequenceFlags(Unit unit, CM2Model* model, BOOL freeze, BOOL force);
    void ResetKeyBoneSequences(Unit unit);
    void OnCollideFalling(Unit unit);
    void CreateVehicleData(Unit unit, const CClientObjCreate* create, int32_t vehicleId);
    void InitializeActivePlayerComponent(Unit unit);
    void SetAnimType(Unit unit, uint8_t animTier);
    void RegisterScript(Unit unit, uint32_t flags);
    void UnregisterScript(Unit unit, uint32_t flags);
    void StopNamePlateSpellbar(Unit unit);
    bool IsCastNotInterruptible(Unit unit);
    bool CanAutoDismount(Unit unit);
    bool ProcessCastNotInterruptible(Unit unit, const SpellRec* spell);
    bool IsNotHostileTo(Unit unit, Unit other);
    bool CanAssist(Unit unit, Unit other, bool ignoreFlags);
    bool CanAttackNow(Unit unit, Unit other);
    bool CanCooperate(Unit unit, Unit other);
    void HandleNPCFeedback(Unit unit);
    CVehicleCamera_C* CreateVehicleCamera(Unit unit);
    bool IsOutdoors(Unit unit);
    int32_t GetPredictedPower(Unit unit, POWER_TYPE powerType);
    bool IgnoresAuraState(Unit unit, const SpellRec* spell);
    bool CheckStealthRules(Unit unit, const SpellRec* spell, int32_t* reason);
    bool CheckShapeshiftRules(Unit unit, const SpellRec* spell, int32_t* reason);
    bool AffectedByAura(Unit unit, int32_t auraType, const SpellRec* spell);
    bool IsInMyPartyOrRaid(Unit unit, Unit other);
    bool IsInMyParty(Unit unit, Unit other);
    uint8_t GetThreatSituation(const WOWGUID& guid);
    bool CalculateThreat(Unit unit, const WOWGUID& guid, uint8_t* status, uint8_t* rawPercent, float* percent, int32_t* threat);
    /** Whom the unit attacks, as the server told it: 0 when it named nobody. */
    inline WOWGUID GetHighestThreatGuid(Unit unit) {
        return unit.State().m_threats ? unit.State().m_threats->m_highest : WOWGUID();
    }
    /** The entry of somebody on its threat list, null when they are not on it. */
    UnitThreat* FindThreat(Unit unit, const WOWGUID& guid);
    UnitThreats& MakeThreats(Unit unit);
    void ReleaseThreatsIfEmpty(Unit unit);
    UnitThreat* CreateThreatEntry(Unit unit, const WOWGUID& guid);
    void UpdateThreat(Unit unit, CDataStore* msg, bool highest);
    bool UpdateThreatEntry(Unit unit, UnitThreat* entry, int32_t highestThreat, bool activePlayer);
    void UpdateThreatStatus(Unit unit);
    void RemoveThreat(Unit unit, const WOWGUID& guid);
    void AddWorldThreatUpdateText(Unit unit, int32_t oldStatus, int32_t newStatus);
    void OnAiReaction(Unit unit, int32_t reaction);
    void DoPowerRegen(Unit unit, POWER_TYPE powerType, uint32_t elapsed);
    void DoPowerRegen(Unit unit, uint32_t elapsed);
    char* GetUnitChosenTitle(Unit unit, char* buffer, uint32_t size, BOOL showTitle, int32_t* lines);
    void RequestTalkEmote(Unit unit, TALKANIMATION index);
    void ChatBubbleShow(Unit unit, int32_t type, const char* text);
    void ChatBubbleRemove(Unit unit);
    void PlayTextEmoteSound(Unit unit, uint32_t emote, uint32_t emoteNum);
    SkillLineAbilityRec* LookupAbility(Unit unit, int32_t spellId);
    int32_t GetAbilitySkillLine(Unit unit, int32_t spellId);
    void SignalPlayerGainsVehicleDataEvent(Unit unit);
    const char* GetUnitName(Unit unit, const char** realm, int32_t followOverride);
    const char* GetVisibleUnitName(Unit unit, const char** realm, int32_t followOverride);
    void SetCharacterModel(Unit unit, CM2Model* model);
    float GetModelScale(Unit unit, uint32_t displayId);
    float GetScaledModelScale(Unit unit, const CreatureDisplayRow* displayInfo, const CreatureModelRow* modelData, float* modelScale);
    float GetModelScale(Unit unit, const CreatureDisplayRow* displayInfo, const CreatureModelRow* modelData);
    void OnMoveUpdate(Unit unit, uint32_t time, int32_t spline, BOOL postInit);
    void UpdateFlightStatus(Unit unit, uint32_t time);
    void UpdateSwimmingStatus(Unit unit, uint32_t time, int32_t spline);
    void StartSwimming(Unit unit, uint32_t time, int32_t spline);
    void StopSwimming(Unit unit, uint32_t time, int32_t spline);
    float GetHeightAboveGround(Unit unit);
    void VehiclePassengerInit(Unit unit);
    void DestroyVehicleCamera(Unit unit);
    void OnVehicleCameraPossiblyNeeded(Unit unit);
    void UpdateDisplay(Unit unit, uint32_t now);
    void UpdateMissileTrajectory(Unit unit);
    void OnVehicleCameraPossiblyUnneeded(Unit unit);
    int32_t UpdateUnitCollisionBox(Unit unit, int32_t skipFitCheck, BOOL force);
    void CreateUnitMount(Unit unit, BOOL force, int32_t updateCollisionBox);
    void ShowLootEffect(Unit unit);
    void CompleteMountTransition(Unit unit);
    void RefreshComponentItem(Unit unit, int32_t itemSlot);
    void UpdateReaction(Unit unit, bool updatePetColors);
    void ApplyModelFade(Unit unit);
    void ComputeSmoothedSwimMatrix(Unit unit, C44Matrix* matrix, float elapsed, int32_t flying);
    int32_t InitializeComponent(Unit unit);
    /// Sees whether the model the unit loaded can be drawn here, and takes its look again when the look means another
    /// model now. False when that is not known yet.
    bool SettleLook(Unit unit);
    /// The look the unit asks CreatureLooks for: the one of its shape, else the one its data names.
    int32_t GetLookId(Unit unit);
    /// The model of a look, for this unit: the choices of a player may put another body in its place.
    const CreatureModelRow* ModelOfLook(Unit unit, const CreatureDisplayRow& display);
    void MountTransitionSetCharacterTransform(Unit unit, float elapsed);
    void UpdateMountTransitionModel(Unit unit);
    int32_t DisplayInfoNeedsUpdate(Unit unit);
    BOOL IsDeadOrAttachmentDying(Unit unit);
    void RecreateNamePlate(Unit unit);
    void ScanAuraSpellsOnDisplayUpdate(Unit unit);
    void OnCollideFallLand(Unit unit, uint32_t oldFlags, int32_t jumping);
    void VehiclePassengerOnUpdateTransport(Unit unit, WOWGUID transport, uint8_t seat, BOOL deferred);
    void HandleBloodPool(Unit unit, uint32_t currentTime);
    void NamePlateAddOrUpdate(Unit unit, const C3Vector& position, CGWorldFrame* worldFrame);
    void ReleaseMissiles(Unit unit);
    void ReleaseMissiles(Unit unit, const C3Vector& position);
    BOOL ShouldShowNamePlate(Unit unit, CGWorldFrame* worldFrame, C3Vector* position);
    void UpdateCritterDisplay(Unit unit);
    void CheckApplyPeriodicClientTriggers(Unit unit);
    /** The frame of its name plate, null while it shows none. */
    inline CGNamePlateFrame* GetNamePlateFrame(Unit unit) {
        return unit.State().m_namePlate ? unit.State().m_namePlate->m_frame : nullptr;
    }
    void MakeNamePlate(Unit unit, CGNamePlateFrame* frame);
    void ReleaseNamePlate(Unit unit);
    void DestroyNamePlate(Unit unit);
    void NamePlateUpdateRaidTarget(Unit unit);
    void UpdateUnitNameText(Unit unit);
    void HandleScaleUpdate(Unit unit, float scale);
    void NPCFlagChanged(Unit unit, uint32_t oldNPCFlags);
    void OnChannelObjectChanged(Unit unit, WOWGUID oldObject, int32_t oldSpell);
    void OnChannelSpellChanged(Unit unit, int32_t oldSpell);
    void OnDynamicFlagsChanged(Unit unit, uint32_t oldFlags);
    void OnFlag2Changed(Unit unit, uint32_t oldFlags);
    void OnFlagChanged(Unit unit, uint32_t oldFlags);
    void OnLevelChange(Unit unit);
    void AddWorldXPGainText(Unit unit, int32_t xpGain);
    void OnLife(Unit unit, bool deadFlagCleared);
    void OnMountDisplayChanged(Unit unit, int32_t displayId);
    void OnPvPFlagChanged(Unit unit, uint8_t oldFlags);
    void OnVirtualItemChanged(Unit unit, VIRTUAL_MONSTER_SLOT slot, int32_t oldItemId);
    void OnVisFlagChanged(Unit unit, uint8_t oldFlags);
    void SetPredictedPower(Unit unit, POWER_TYPE powerType, int32_t value);
    void SetSheatheState(Unit unit, WEAPONMODE weaponMode, BOOL instant, BOOL noSend);
    void UpdateClientStandState(Unit unit, UNITSTANDSTATE standState);
    void UpdateModelScale(Unit unit, const CreatureModelRow* modelRec);
    void UpdateScriptRegistration(Unit unit);
    void UpdateUnitNameColor(Unit unit);
    void UpdateBreathState(Unit unit, uint32_t time);
    void UpdateModelTint(Unit unit, uint32_t time);
    void CreateRipple(Unit unit, uint32_t trigger);
    void SmoothFacingAngle(Unit unit, float facing);
    void RotateWheels(Unit unit);
    BOOL CanPlayTurnAnim(Unit unit);
    BOOL CanPlayEmoteAnim(Unit unit);
    void UpdateDelayedSpellVisualKits(Unit unit);
    void PlayFallLandAnimation(Unit unit, uint32_t oldFlags, int32_t jumping);
    void HandleEnvironmentDamage(Unit unit, ENVIRONMENTAL_DAMAGE_TYPE type, int32_t damage, int32_t absorbed, int32_t resisted);
    bool CheckSelfResurrect(Unit unit);
    BOOL ChooseDeathAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseSpellVisualKitAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseCombatAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseShuffleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL ChooseStandStateAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL HasAnim466(Unit unit);
    int32_t GetSpellVisualKitAnim(Unit unit, uint32_t* anim, SpellVisualKitRec::KIT_FLAGS* kitFlags);
    uint32_t ResolveAnimForModel(Unit unit, uint32_t animId, CM2Model* model);
    void ClearLockedTarget(Unit unit);
    void PlayDeathAnimation(Unit unit, BOOL force);
    UNIT_REACTION UnitReaction(int32_t factionTemplate, Unit unit);
    bool IsFriendly(Unit unit, Unit other);
    bool IsHatedTowards(Unit unit, Unit other);
    uint64_t GetComboPointTarget(Unit unit);
    bool IsVehiclePassengerSeated(Unit unit);
    const VehicleSeatRec* GetPassengerSeatRec(Unit unit);
    void UpdateWeaponTrails(Unit unit, const uint32_t* color, uint32_t duration);
    int32_t ApplyAttachmentAnimOverride(Unit unit, const M2BoneSequenceInfo* mount, const M2BoneSequenceInfo* base, const M2BoneSequenceInfo* torso, BOOL hasTorso, M2BoneSequenceInfo* mountOut, M2BoneSequenceInfo* baseOut, M2BoneSequenceInfo* torsoOut, int32_t* keepBase, int32_t* keepTorso);
    void ProcessAnimationEvent(Unit unit, M2BoneSequenceInfo* slot, uint32_t currentAnim, int32_t torso, uint32_t previousAnim, int32_t blend, BOOL keepVariation);
    BOOL ShouldSplitTorsoAnimation(Unit unit, uint32_t animId, uint32_t currentAnim);
    void UpdateHandItemAnimEffects(Unit unit, bool force);
    void ShowHandItemSpellEffects(Unit unit, BOOL show, BOOL force);
    void SetHandItemSpellEffectsVisible(Unit unit, BOOL visible);
    void PropagateSmoothFacing(Unit unit, float facing);
    int32_t UpdateObjectNameStringForUnit(Unit unit, int32_t flags, char* buffer, uint32_t size, BOOL resolveMirrorImage);
    void RenderAutoTrackCursor(Unit unit);
    void UpdateChannelEffects(Unit unit);
    void CreateOrDestroyObjectEffectManager(Unit unit);
    void UpdateBaseAnimation(Unit unit, uint32_t playbackFlags, int32_t flags);
    void UpdatePartyMemberPetState(Unit unit);
    void ExecuteClientControlUpdate(Unit unit, WOWGUID guid, uint8_t state);
    UNIT_REACTION UnitReaction(Unit unit, Unit other);
    float GetPlayerDiscount(Unit unit, Unit other);
    void SetAttacking(Unit unit, WOWGUID guid);
    void UpdateObjectEffectMovementStates(Unit unit);
    void DestroyUnitMount(Unit unit, int32_t doNotUpdateAnim);
    void SetMountModel(Unit unit, CM2Model* model);
    void OnDeathAnimate(Unit unit);
    void ReadLootList(Unit unit, CDataStore* msg);
    void RemoveLootEffect(Unit unit);
    void DropTargetOnDeath(Unit unit);
    void ClearTrackingTarget(Unit unit, bool faceTarget, bool stopMovement);
    void HandleTracking(Unit unit, float drunkness, float turnOffset);
    void OnSetPitchLocal(Unit unit, uint32_t eventTime, float pitch);
    void OnPitchToAngleLocal(Unit unit, uint32_t eventTime, float pitch);
    void OnTurnToAngleLocal(Unit unit, uint32_t eventTime, float facing);
    void OnSetRawFacingLocal(Unit unit, uint32_t eventTime, float facing);
    void UpdatePetReaction(Unit unit);
    void ClearThreatList(Unit unit);
    bool IsDuelingWith(Unit unit, Unit other);
    void PlayEmoteAnimation(Unit unit, uint32_t emote);
    int32_t OnMoveEvent(Unit unit, NETMESSAGE msgId, uint32_t eventTime, CDataStore* msg);
    int32_t OnSpeedChangeEvent(Unit unit, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    int32_t OnMoveModePacket(Unit unit, uint32_t time, NETMESSAGE msgId, CDataStore* msg);
    int32_t OnSplineMoveEffectPacket(Unit unit, NETMESSAGE msgId);
    int32_t OnSplineSpeedChange(Unit unit, NETMESSAGE msgId, float value);
    int32_t OnMoveUnRoot(Unit unit, uint32_t time, const CMovementStatus& status);
    int32_t OnUnitMoveEvent(Unit unit, uint32_t time, const CMovementStatus& status);
    int32_t OnKnockBack(Unit unit, uint32_t time, const CMovementStatus& status, CDataStore* msg);
    void OnKnockBackLocal(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg);
    void OnMovementInitiated(Unit unit, bool clearTracking, bool keepLoot);
    int32_t SendMovementUpdate(Unit unit, uint32_t messageId);
    void SetActiveMover(uint64_t guid);
    void StartMissileTrajectoryTargeting(Unit unit, const VehicleRec* vehicleRec);
    int32_t VehiclePassengerStartWaitingForVehicleTransitionAnim(Unit unit, uint64_t transport, uint8_t seat);
    /** The sounds it holds, made when it is about to play one through a handle. */
    UnitSound& MakeSound(Unit unit);
    /** Frees the box of its sounds once no handle holds one. Called after each use and once a frame it is drawn. */
    void ReleaseSoundIfSilent(Unit unit);
    /** The effects and the missiles it holds; a box that holds none when the unit has no box. To read only. */
    inline const UnitEffects& Effects(Unit unit) {
        return unit.State().m_effects ? *unit.State().m_effects : s_noEffects;
    }
    /** The same to write in, made when it is not there: an effect or a missile is about to be linked to it. */
    UnitEffects& MakeEffects(Unit unit);
    /** Frees the box once it holds nothing. Never while a function walks one of its lists. */
    void ReleaseEffectsIfNone(Unit unit);
    void ClearAttackRound(Unit unit);
    /** Its last round as an attacker; one that names nobody when none waits. */
    inline const ATTACKROUNDINFO& AttackRound(Unit unit) {
        return unit.State().m_attackRound ? unit.State().m_attackRound->m_round : s_noAttackRound;
    }
    ATTACKROUNDINFO& MakeAttackRound(Unit unit);
    void ReleaseAttackRoundIfOver(Unit unit);
    void SetUICastingSpell(Unit unit, int32_t spellId, const WOWGUID& target, int32_t castTime);
    void SetUIChannelSpell(Unit unit, int32_t spellId, int32_t duration);
    bool SetTrackingTarget(Unit unit, const WOWGUID& target, int32_t type);
    void ClearCastingSpell(Unit unit, int32_t spellId, bool clearChannel, bool fullClear);
    void AttachPrecastMissileModel(Unit unit, const SpellVisualRec* visual, uint8_t castCount);
    void SpellInterrupted(Unit unit, uint8_t castCount, int32_t spellId);
    void ResetUICastingSpell(Unit unit);
    void OnKeyBoneAnimEnd(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId);
    int32_t OnAttackIconPressed(Unit unit, WOWGUID target, BOOL useGiven);
    int32_t VerifyAttackIconPressed(Unit unit, WOWGUID* target, BOOL useGiven, int32_t checkRange, bool autoTarget, bool showErrors);
    void MakeAuras(Unit unit);
    /** The cast and the channel the unit shows; all zero while it shows neither. Not to be kept across a call that may end them. */
    inline const UnitCast& Cast(Unit unit) {
        return unit.State().m_cast ? *unit.State().m_cast : s_noCast;
    }
    UnitCast& MakeCast(Unit unit);
    void ReleaseCastIfIdle(Unit unit);
    const AuraData& AuraAt(Unit unit, uint32_t index);
    void AddAuraSlot(Unit unit, uint8_t slot);
    void SortAuras(Unit unit);
    void ReleaseAurasBySpell(Unit unit, int32_t spellId);
    void PlayParryAnimation(Unit unit);
    void HandleAnimEvent(Unit unit, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time);
    void HandleCombatAnimEvent(Unit unit, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time);
    void PlayEmoteSound(Unit unit, int32_t soundKitId, bool checkCVars, int32_t fileIndex);
    void PlayRangedItemPull(Unit unit);
    void ShakeCameraOnHit(Unit unit);
    void TriggerDamageFeedback(Unit unit);
    void CreateProceduralEffect(Unit unit, const SpellRec* spell, const SpellVisualRec* visual, const SpellVisualKitRec* kit, int32_t expireTime, uint32_t flags, WOWGUID guid);
    void HandleSpellEventSound(Unit unit);
    BOOL IsHostileCritter(Unit unit);
    float GetSpellChanceToCrit(Unit unit);
    void InsertSortedAura(Unit unit, uint32_t list, uint32_t auraIndex, int32_t position);
    uint32_t GetSortedAuraSlot(Unit unit, int32_t index, const char* name, const char* rank, uint32_t filter);
    void OnAuraAdded(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId);
    void OnAuraRemoved(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId);
    bool IsPlayingWeaponAnim(Unit unit);
    void SetSheatheStateInstant(Unit unit);
    void SetSheatheStateAnimate(Unit unit);
    int32_t SheatheHandItem(Unit unit, uint32_t hand, int32_t sheathe);
    BOOL ShowRangedWeapon(Unit unit, bool sheathed, bool* rightHand);
    int32_t UnsheatheRightWeapon(Unit unit);
    int32_t UnsheatheLeftWeapon(Unit unit);
    void AnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time);
    void MountAnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time);
    void OnBaseAnimEnd(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId);
    void ExchangeSheathedWeapon(Unit unit, const C3Vector* position, uint32_t hand, uint32_t flag);
    int32_t GetPrecastStartAnim(Unit unit);
    void BowModelLoaded(CM2Model* model, void* arg);
    void PlayWoundAnimKit(Unit unit, int32_t crit);
    UnitBloodRec* GetBloodRecord(Unit unit);
    void ModifyPredictedPower(Unit unit, POWER_TYPE powerType, int32_t delta);
    void AddWorldText(Unit unit, const WOWGUID& source, MISS_REASON reason, const SpellRec* spell, bool periodic);
    void AddWorldHealingText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, int32_t unused6);
    void AddWorldHonorGainText(Unit unit, int32_t honor, int32_t pvpRank, const char* victimName);
    void PlayCombatSpellMissEffects(Unit unit, uint32_t reason, const WOWGUID& source);
    void CreateMissile(Unit unit, const SpellCastTargetPoint* point, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay);
    void CreateMissile(Unit unit, const TSStackArray<SpellCastTargetPoint>* points, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay);
    CM2Model* CreateItemModel(Unit unit, uint32_t displayId, uint32_t inventoryType, float* scale);
    CM2Model* CreateItemModel(Unit unit, uint32_t hand, float* scale);
    void CreateMissile(Unit unit, const WOWGUID* target, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, int32_t hit, MISS_REASON missReason, MISS_REASON reflectResult, const SpellVisualRec* rec, int32_t spellId, const TSStackArray<WOWGUID>* targets, const TSStackArray<MISS_REASON>* missReasons, const TSStackArray<MISS_REASON>* reflectResults, uint32_t delay);
    void DeleteMissiles(Unit unit);
    void OnAuraUpdate(Unit unit, CDataStore* msg, bool updateAll);
    void OnAttackStop(Unit unit, uint64_t previousTarget, int32_t nowDead);
    void PlayAttackerRound(Unit unit, const ATTACKROUNDINFO& info);
    void PlayVictimRound(Unit unit, const ATTACKROUNDINFO& info);
    void PlayVictimWorldFeedback(Unit unit, const ATTACKROUNDINFO& info);
    void OnMonsterMove(Unit unit, CDataStore* msg, NETMESSAGE msgId, uint64_t transport, uint8_t seat, int32_t flush);
    void FaceTarget(Unit unit, const WOWGUID& target, int32_t flush);
    int32_t DeferVehicleTransitionSpline(Unit unit, CDataStore* msg, uint64_t transport, uint8_t seat);
    int32_t VehiclePassengerShouldWaitForVehicleTransitionAnim(Unit unit, uint64_t transport, uint8_t seat);
    void AddWorldDamageText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, bool periodic, bool spellColor);
    void UpdateSpellCastBars(Unit unit, uint32_t time);
    void OnChannelUpdate(Unit unit, int32_t remaining);
    void ClearUIChannel(Unit unit);
    void RemoveChannelEffects(Unit unit, int32_t spellId);
    void DelayCast(Unit unit, int32_t delay);
    void SetUICastingDirect(Unit unit, int32_t spellId, const WOWGUID& target, uint32_t start, uint32_t end);
    void SetUIChannelDirect(Unit unit, int32_t spellId, uint32_t start, uint32_t end);
    void UpdateChainTargets(Unit unit, const TSStackArray<WOWGUID>& targets, int32_t spellId);
    void FillPartyMemberPetState(Unit unit, CGPartyPetState* state);
    void TrackingStopMove(Unit unit, uint32_t time);
    bool CanMoveTo(Unit unit, int32_t action, const C3Vector& position);
    bool GetInteractDistanceOfAction(Unit unit, int32_t action, const WOWGUID& guid, float* distance);
    bool IsValidFollowTarget(Unit unit, Unit other);
    void HandleTrackingMoveThreshold(Unit unit);
    void TrackingStartMove(Unit unit, uint32_t time);
    void TrackingSetPitch(Unit unit, uint32_t time, float pitch);
    void TrackingSetTurn(Unit unit, uint32_t time, float facing);
    bool HandleTrackingPitch(Unit unit, float targetZ, float z, float pitch, float maxStep, uint32_t time, bool* overshoot);
    bool HandleTrackingFacing(Unit unit, float facing, float maxTurn, uint32_t time);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug features (Unit_C_Debug.cpp), stripped from the 3.3.5 release build.
    int32_t GetDebugStateInfo(Unit unit, ATTACKROUNDINFO* info);
    void DebugPathingPreAnimate(Unit unit);
    void RenderDebugPathing(Unit unit);
    void SetDebugHitRolls(Unit unit, const ATTACKROUNDINFO& info);
#endif

    void ClearWeaponTrailHandles(Unit unit);
    const CreatureSoundDataRec* GetMountSoundDataRec(Unit unit);
    BOOL IsSplashing(Unit unit, const C3Vector& position);
    void GetFootprintInfo(Unit unit, int32_t* textureId, float* size);
    void GetSwimMatrix(Unit unit, C44Matrix& matrix);
    void PlayFidgetSound(Unit unit, uint32_t fidgetNumber);
    void HandlePlayStandSound(Unit unit, uint32_t eventId, int32_t unused3);
    void HandleFootfallAnimEvent(Unit unit, const C3Vector& position);
    void RefreshDataPointers(Unit unit);
    void ProcessEmoteQueue(Unit unit);
    uint32_t ChooseAnimation(Unit unit, uint32_t selectionMask, uint32_t* playbackFlags, BOOL* usedDefault);
    int32_t OnTurnStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t left);
    int32_t OnPitchStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t up);
    void OnTeleportAck(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg);
    void FootstepAnimEventHit(Unit unit, const C3Vector* position, int32_t left);
    void AddAuraEffect(Unit unit, uint32_t index, const SpellRec* spell);
    void RemoveAuraEffect(Unit unit, uint32_t index, const SpellRec* spell);
    void ShowBloodSpurt(Unit unit, const WOWGUID& attacker, int32_t large);
    const CreatureSoundDataRec* GetSoundData(Unit unit);
    void PlayBaseAnimation(Unit unit, uint32_t animId, int32_t playbackFlags);
}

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
void WriteMovementPacket(Unit unit, uint32_t msgId, CDataStore* msg, int32_t include);

int32_t CreatureSoundDataGetFidgetSound(const CreatureSoundDataRec* rec, uint32_t index);
float CreatureSoundDataGetFidgetDelayMin(const CreatureSoundDataRec* rec);
float CreatureSoundDataGetFidgetDelayMax(const CreatureSoundDataRec* rec);

int32_t MissileTrajectoryObjectCallback(void* param, uint32_t flags, uint64_t param64, uintptr_t param32);
