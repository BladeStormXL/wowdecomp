#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/game-objects/GameObjectDef.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/C44Matrix.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"
#include "game/entities/game-objects/ShipPath.h"
#include "game/network/Types.h"
#include "game/entities/game-objects/GameObject.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/movement/Passenger.h"
#include "game/sound/SoundInterface2.h"
#include "game/world/map/CMap.h"

static const float MAX_SHOP_DISTANCE = 5.5555553f;
static const float MAX_BIND_DISTANCE = 10.0f;
static const float MAX_LOOT_DISTANCE = 5.0f;
static const float MAX_OBJ_INTEREST_RADIUS = 100.0f;
static const float MAX_SITCHAIRUSE_DISTANCE = 3.0f;
static const float MAX_SITCHAIR_DISTANCE_SQUARED = 0.16666667f;

enum LOCK_ACTION : int32_t;

class SpellRec;
class CMapBaseObj;
class CDataStore;
class CGGameObject_C;
class CGTooltip;
class CM2Model;
struct CMapEntity;
class DestructibleModelDataRec;
class GameObjectStats;
class GameObjectStats_C;
class LockRec;
enum GAME_ERROR_TYPE : int32_t;

class CGGameObject_C_TypeBase {
    public:
    CGGameObject_C* m_owner;
    uint32_t m_useErrorType;
    float m_interactDistance;

    virtual ~CGGameObject_C_TypeBase();
    virtual bool CanBeSolid() const;
    virtual bool ShouldFadeIn() const;
    virtual bool CanHighlight() const;
    virtual BOOL IsHighlightSuppressed() const;
    virtual int32_t CanChangeCursor() const;
    virtual bool CanUse() const;
    virtual bool CanUseNow(GAME_ERROR_TYPE* error = nullptr, float* distance = nullptr, const char** errorText = nullptr) const;
    virtual int32_t CheckRange() const;
    virtual bool Use();
    virtual void OnUpdateFlags(uint32_t changed);
    virtual void OnUpdateAnimProgress();
    virtual void UpdateState(int32_t oldState, int32_t newState);
    virtual int32_t Animate(float elapsed);
    virtual void ShouldRender(uint32_t flags, int32_t& render, int32_t& hidden);
    virtual float GetBaseAlpha() const;
    virtual void HandleAnimEvent(uint32_t eventId, uint32_t data, const C3Vector& position, uint32_t time);
    virtual int32_t HandleAnimInterrupted();
    virtual void HandleAnimFinished();
    virtual void ActivateOneShotAnim(uint32_t anim);
    virtual const char* DebugStatus();
    virtual C3Vector GetPosition() const;
    virtual C3Vector GetRawPosition() const;
    virtual float GetFacing() const;
    virtual float GetRawFacing() const;
    virtual float GetSpeed() const;
    virtual void AddPassenger(CPassenger* passenger, int32_t reason);
    virtual BOOL IsPointInside(const C3Vector& point) const;
    virtual CMapBaseObj* GetMapObjectTransportID() const;
    virtual void PostInit(bool reenable);
    virtual void PostInitWithStats();
    virtual void Reenable();
    virtual void Disable();
    virtual void PostReenable();
    virtual ShipPath* GetShipPath() const;
    virtual void UpdateMovement(uint32_t time, uint32_t elapsed);
    virtual void UpdateDisplay(uint32_t now);
    virtual void UpdateDisabled();
    virtual void StartInteraction();
    virtual void CloseInteraction();
    virtual void AddToolTipInfo(CGTooltip* tooltip);
    virtual uint32_t GetSequenceTimeFromRealTime(uint32_t time) const;
    virtual uint32_t GetTransportUpdateTime() const;
    virtual float GetInteractDistance() const;

    CGGameObject_C_TypeBase(CGGameObject_C* owner);
};

// Display state passed to CGGameObject_C::SetDisplayState/UpdateState;
// distinct from the model animation IDs (ANIMSTATE_*).
enum GAMEOBJECT_DISPLAY_STATE : int32_t {
    GAMEOBJECT_DISPLAY_STATE_OPEN = 0,
    GAMEOBJECT_DISPLAY_STATE_CLOSED = 1,
    GAMEOBJECT_DISPLAY_STATE_DESTROYED = 2,
};

enum : int32_t {
    ANIMSTATE_SPAWN = 0,
    ANIMSTATE_CLOSED = 1,
    ANIMSTATE_OPENING = 2,
    ANIMSTATE_OPEN = 3,
    ANIMSTATE_CLOSING = 4,
    ANIMSTATE_DESTROYING = 5,
    ANIMSTATE_DESTROYED = 6,
    ANIMSTATE_REBUILDING = 7,
    ANIMSTATE_FIRSTCUSTOM = 8,
    ANIMSTATE_CUSTOM0 = 8,
    ANIMSTATE_CUSTOM1 = 9,
    ANIMSTATE_CUSTOM2 = 10,
    ANIMSTATE_CUSTOM3 = 11,
    ANIMSTATE_DESPAWN = 12,
    NUM_GAMEOBJ_ANIMSTATES = 13,
};

// CGGameObject_C::m_pendingOneShotAnim: index into s_oneShotAnims, queued until the model loads (inferred names).
enum : int32_t {
    ONE_SHOT_ANIM_NONE = 0,
    ONE_SHOT_ANIM_SPAWN = 1,
    ONE_SHOT_ANIM_CUSTOM0 = 2,
    ONE_SHOT_ANIM_CUSTOM1 = 3,
    ONE_SHOT_ANIM_CUSTOM2 = 4,
    ONE_SHOT_ANIM_CUSTOM3 = 5,
    ONE_SHOT_ANIM_DESPAWN = 6,
    NUM_ONE_SHOT_ANIMS = 7,
};

class CGGameObject_C_TypeAnimated : public CGGameObject_C_TypeBase {
    static const char* const s_statusString[NUM_GAMEOBJ_ANIMSTATES];

    protected:
    static const uint32_t s_stateAnimSequence[NUM_GAMEOBJ_ANIMSTATES];

    int32_t m_animState;
    int32_t m_pendingAnimState;
    int32_t m_nextAnimTime;
    SI2SoundHandle m_sound;

    public:
    ~CGGameObject_C_TypeAnimated() override;
    bool ShouldFadeIn() const override;
    void OnUpdateFlags(uint32_t changed) override;
    void OnUpdateAnimProgress() override;
    void UpdateState(int32_t oldState, int32_t newState) override;
    int32_t Animate(float elapsed) override;
    void HandleAnimEvent(uint32_t eventId, uint32_t data, const C3Vector& position, uint32_t time) override;
    int32_t HandleAnimInterrupted() override;
    void HandleAnimFinished() override;
    void ActivateOneShotAnim(uint32_t anim) override;
    const char* DebugStatus() override;
    void PostInit(bool reenable) override;
    void Disable() override;
    void PostReenable() override;
    void UpdateDisplay(uint32_t now) override;
    void UpdateDisabled() override;
    virtual void UpdateAnimState(uint32_t newState);

    CGGameObject_C_TypeAnimated(CGGameObject_C* owner);
    void ResetAnimState();

    protected:
    void SetSequence(CM2Model* model);
};

class CGGameObject_C_Type_Null : public CGGameObject_C_TypeBase {
    public:
    bool CanUse() const override;
    const char* DebugStatus() override;
    virtual bool CanUseNow(GAME_ERROR_TYPE* error, float* distance) const;

    CGGameObject_C_Type_Null(CGGameObject_C* owner);
};

class CGGameObject_C_Type_WorldObj : public CGGameObject_C_TypeBase {
    public:
    static void SequenceFinishedHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);

    protected:
    CMapEntity* m_objectId;

    public:

    ~CGGameObject_C_Type_WorldObj() override;
    bool CanBeSolid() const override;
    bool CanHighlight() const override;
    bool CanUse() const override;
    CMapBaseObj* GetMapObjectTransportID() const override;
    void PostInitWithStats() override;
    void Disable() override;
    void PostReenable() override;
    virtual void CreateWorldObj();
    virtual void DestroyWorldObj();

    CGGameObject_C_Type_WorldObj(CGGameObject_C* owner);
};

class CGGameObject_C_Type_TransportBase : public CGGameObject_C_Type_WorldObj {
    public:
    TSExplicitList<CPassenger, offsetof(CPassenger, m_link)> m_passengers;
    C3Vector m_position;
    float m_speed;
    uint32_t m_pathTime;
    uint32_t m_worldObjectReady;
    int32_t m_currentState;
    uint32_t m_transportUpdateTime;

    ~CGGameObject_C_Type_TransportBase() override;
    C3Vector GetPosition() const override;
    C3Vector GetRawPosition() const override;
    float GetSpeed() const override;
    void AddPassenger(CPassenger* passenger, int32_t reason) override;
    BOOL IsPointInside(const C3Vector& point) const override;
    void PostInitWithStats() override;
    void Reenable() override;
    void Disable() override;
    void PostReenable() override;
    uint32_t GetTransportUpdateTime() const override;

    CGGameObject_C_Type_TransportBase(CGGameObject_C* owner);
    protected:
    void MovePassengers(int32_t* foundCameraTarget);
    float UpdateCurrentVelocity(uint32_t elapsed, const C3Vector& position, C3Vector* direction);
};

class CGGameObject_C_Type_MapObjTransport : public CGGameObject_C_Type_TransportBase {
    public:
    ShipPath m_shipPath;
    uint32_t m_currentLeg;

    void UpdateState(int32_t oldState, int32_t newState) override;
    void AddPassenger(CPassenger* passenger, int32_t reason) override;
    void PostInitWithStats() override;
    void PostReenable() override;
    ShipPath* GetShipPath() const override;
    void UpdateMovement(uint32_t time, uint32_t elapsed) override;
    uint32_t GetSequenceTimeFromRealTime(uint32_t time) const override;

    CGGameObject_C_Type_MapObjTransport(CGGameObject_C* owner);
    void InitializeMovement();
    void UpdateObjectEffectState(uint32_t anim);
};

struct DestructibleBuildingState {
    const char* m_modelName;
    int32_t m_displayId;
    CMapEntity* m_object;
    uint8_t m_loading;
    uint8_t m_animate;
    uint8_t unknown_000E[2];
};

class CGGameObject_C_Type_DestructibleBuilding : public CGGameObject_C_Type_WorldObj {
    public:
    static void AmbientSequenceFinishedHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param);
    static void DestructSequenceFinishedHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    static void ImpactEffectSequenceFinishedHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    static void MovedDoodadSequenceHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);

    DestructibleBuildingState m_states [NUM_DESTRUCTIBLE_STATES];
    int32_t m_previousState;
    float m_baseZ;
    uint32_t m_animStartTime;
    uint32_t m_animDuration;
    CMapEntity* m_rebuildEffect;
    CMapEntity* m_baseCollision;
    float m_sinkDepth;
    float m_previousSinkDepth;
    SI2SoundHandle m_sound;
    CDestructibleProxy m_proxy;
    const DestructibleModelDataRec* m_modelData;
    uint8_t m_loadPending;
    uint8_t m_animating;

    ~CGGameObject_C_Type_DestructibleBuilding() override;
    bool CanHighlight() const override;
    BOOL IsHighlightSuppressed() const override;
    void OnUpdateFlags(uint32_t changed) override;
    void HandleAnimEvent(uint32_t eventId, uint32_t data, const C3Vector& position, uint32_t time) override;
    void PostInit(bool reenable) override;
    void PostInitWithStats() override;
    void Disable() override;
    void PostReenable() override;
    void UpdateDisplay(uint32_t now) override;
    void CreateWorldObj() override;
    void DestroyWorldObj() override;
    C3Vector GetNamePosition() const;

    CGGameObject_C_Type_DestructibleBuilding(CGGameObject_C* owner);
    uint16_t GetImpactEffectDoodadSet(int32_t state) const;
    uint16_t GetDestructionDoodadSet(int32_t state) const;
    uint16_t GetAmbientDoodadSet(int32_t state) const;
    void UpdateDestructibleState();
};

class CGGameObject_C_Type_FishingNode : public CGGameObject_C_TypeAnimated {
    public:
    bool CanUse() const override;

    CGGameObject_C_Type_FishingNode(CGGameObject_C* owner);
};

class CGGameObject_C_Type_GuildBank : public CGGameObject_C_TypeAnimated {
    public:
    int32_t CanChangeCursor() const override;
    bool Use() override;
    void StartInteraction() override;

    CGGameObject_C_Type_GuildBank(CGGameObject_C* owner);
};

class CGGameObject_C_Type_MeetingStone : public CGGameObject_C_TypeAnimated {
    public:
    bool Use() override;
    void AddToolTipInfo(CGTooltip* tooltip) override;

    CGGameObject_C_Type_MeetingStone(CGGameObject_C* owner);
    int32_t CheckUseRange(uint32_t level) const;
};

class CGGameObject_C_Type_Ritual : public CGGameObject_C_TypeAnimated {
    public:
    bool CanUseNow(GAME_ERROR_TYPE* error, float* distance, const char** errorText) const override;

    CGGameObject_C_Type_Ritual(CGGameObject_C* owner);
};

class CGGameObject_C : public CGObject_C, public CGGameObject {
    public:
    static void Initialize();
    static void Shutdown();
    bool IsTracked() const;

    CPassenger m_passenger;
    TSLink<CGGameObject_C> m_transportLink;
    private:
    static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param);
    static int32_t OnAnimProgressChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
    static int32_t OnFlagsChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
    static int32_t OnStateChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
    static void SequenceCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    CGGameObject_C_TypeBase* m_baseObj;

    public:
    const GameObjectStats* m_stats;
    C44Matrix m_matrix;
    CAaBox m_worldBounds;
    uint32_t m_transportTimeOffset;
    int32_t m_displayState;
    int32_t m_pendingOneShotAnim;
    BOOL m_hasWorldBounds;
    CM2Model* m_lootEffect;
    OBJECT_EFFECT_STATE m_effectAnimState;

    C3Vector GetPosition() const override;
    C3Vector GetRawPosition() const override;
    void UpdateWorldObject(int32_t skipEntityUpdate) override;
    float GetFacing() const override;
    float GetRawFacing() const override;
    C4Quaternion GetRotation() const override;
    void ModelLoaded(CM2Model* model) override;
    uint64_t GetTransportGUID() const override;
    BOOL IsQuestGiver() const override;
    void UpdateInteractIconAttach() override;
    int32_t Animate(float elapsed) override;
    BOOL IsSolidSelectable() const override;
    BOOL IsCollidable(int32_t flags) const override;
    BOOL IsHighlightSuppressed() const override;
    int32_t GetModelFileName(const char** name) const override;
    void ShouldRender(uint32_t flags, int32_t& render, int32_t& hidden) override;
    C44Matrix GetMatrix() const override;
    const char* GetObjectName() const override;
    BOOL ShouldFadeIn() const override;
    float GetBaseAlpha() const override;
    bool IsTransport() const override;
    BOOL IsPointInside(const C3Vector& point) const override;
    int32_t AddPassenger(CPassenger* passenger, int32_t reason) override;
    float GetSpeed() const override;
    virtual ShipPath* GetShipPath() const;
    C3Vector GetNamePosition() const override;
    void RefreshInteractIcon() override;
    void UpdateInteractIcon() override;
    BOOL CanHighlight() const override;
    int32_t FloatingTooltip() const override;
    void OnRightClick() override;
    int32_t GetPageTextID(void (*callback)(int32_t, const WOWGUID&, void*, bool)) const override;
    void PostReenable() override;

    CGGameObject_C(uint32_t time, const CClientObjCreate& create);
    ~CGGameObject_C() override;
    void Disable() override;
    void Reenable() override;
    void AddToolTipInfo(CGTooltip* tooltip);
    bool CanUse() const;
    bool IsCreatorOnlyUse() const;
    void CheckForPassiveHighlight();
    BOOL CanUseNow() const;

    CGGameObject_C_TypeBase* GetBaseObject() const { // (inferred)
        return this->m_baseObj;
    }

    uint32_t GetDisplayID() const;
    int32_t CheckRange() const;
    void CloseInteraction();
    void UseObject();
    CMapEntity* CreateWorldObject(uint64_t guid, BOOL waitLoad, uint32_t doodadSetCount, const int16_t* doodadSets);
    void AddWorldDamageText(int32_t amount);
    void AddWorldHealingText(int32_t amount, const SpellRec* spell);
    const char* GetCloseText() const;
    void GetCursorFile(char* buffer, uint32_t size) const;
    float GetInteractDistanceSquared() const;
    const char* GetOpenText() const;
    uint32_t GetPropertyValue(uint32_t propertyIndex) const;
    int32_t GetPageTextMaterial() const;
    int32_t GetPageTextLanguage() const;
    bool IsValidOpenAction(LOCK_ACTION action) const;
    void LoadBaseObject(GameObjectStats_C* stats);
    void PlayCustomAnim(uint32_t anim);
    void PostInit(uint32_t time, const CClientObjCreate& create, bool reenable);
    void ResetDisplayState();
    void SetDisplayState(int32_t state);
    UNIT_REACTION ObjectReaction(const CGUnit_C* unit) const;
    LockRec* GetLockRec() const;
    bool IsValidTargetForSpell(const WOWGUID& item, int32_t spellId) const;
    int32_t CanChangeCursor() const;
    void SetPathProgress(float progress);
    void SetStorage(uint32_t* storage, uint32_t* saved);
    void ShowLootEffect();
    void StartInteraction();
    void UpdateObjectEffectAnimationStates(uint32_t anim);
    CAaBox GetWorldBounds() const;
    void UpdateDisplay(uint32_t now);
    uint32_t GetProperty(int32_t propertyId) const;
    bool IsLocked(int32_t* spellId, int32_t* skillValue, int32_t* requiredSkill, CGItem_C** key, uint32_t* entry) const;
    bool IsUsableInCombat() const;
    bool IsUsableMounted() const;
    bool IsUsableWhileImmune() const;

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature (Unit_C_Debug.cpp), stripped from the 3.3.5 release build.
    const char* GetDebugStatus() const;
#endif

    private:
    const char* GetModelFileNameInternal() const;
};

void ApplyGameObjectArtKit(CM2Model* model, int32_t artKit);
void GameObject_C_ProcessAnimEvent(uint32_t eventId, uint32_t displayId, uint32_t data, const C3Vector& position, SI2SoundHandle* sound);
int32_t Packet_SMSG_GAMEOBJECT_CUSTOM_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GAMEOBJECT_DESPAWN_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GAMEOBJECT_PAGETEXT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
