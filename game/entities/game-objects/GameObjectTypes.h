#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <variant>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/game-objects/ShipPath.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/movement/Passenger.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/Types.h"
#include "game/world/map/CMap.h"

/**
 * For the sources of the game objects only: what the client keeps of one beside its fields, and the tables which say
 * what each type does. Everybody else goes through GameObjects.h.
 */

class DestructibleModelDataRec;
class CM2Model;
class GameObjectStats;
class TransportAnimationRec;
class TransportRotationRec;
enum GAME_ERROR_TYPE : int32_t;
struct CMapEntity;

constexpr float GAME_OBJECT_LOOT_DISTANCE = 5.0f;
constexpr float GAME_OBJECT_SHOP_DISTANCE = 5.5555553f;
constexpr float GAME_OBJECT_BIND_DISTANCE = 10.0f;
constexpr float GAME_OBJECT_CHAIR_DISTANCE = 3.0f;
constexpr float GAME_OBJECT_FISHING_DISTANCE = 100.0f;

// The animations a game object goes through. ANIMSTATE_NONE: none yet.
enum : int32_t {
    ANIMSTATE_NONE = -1,
    ANIMSTATE_SPAWN = 0,
    ANIMSTATE_CLOSED = 1,
    ANIMSTATE_OPENING = 2,
    ANIMSTATE_OPEN = 3,
    ANIMSTATE_CLOSING = 4,
    ANIMSTATE_DESTROYING = 5,
    ANIMSTATE_DESTROYED = 6,
    ANIMSTATE_REBUILDING = 7,
    ANIMSTATE_CUSTOM0 = 8,
    ANIMSTATE_CUSTOM1 = 9,
    ANIMSTATE_CUSTOM2 = 10,
    ANIMSTATE_CUSTOM3 = 11,
    ANIMSTATE_DESPAWN = 12,
    NUM_GAMEOBJ_ANIMSTATES = 13,
};

// ---- What the client keeps for one type alone

/** Of a type which is a model that opens, closes, breaks and plays what the server asks. */
struct AnimatedState {
    int32_t m_animState = ANIMSTATE_NONE;
    int32_t m_pendingAnimState = ANIMSTATE_NONE; // the one whose end is waited for
    int32_t m_nextAnimTime = -1;
    SI2SoundHandle m_sound; // the last one of its animations which goes on
};

constexpr uint32_t MAX_CHAIR_SLOTS = 5;

/** Of a chair: where one sits. */
struct ChairState {
    C3Vector m_slots[MAX_CHAIR_SLOTS] = {};
    uint32_t m_slotCount = 0;
};

/** Of the sign of a dungeon difficulty. */
struct DifficultyState {
    SI2SoundHandle m_sound;
};

/** One of the looks of a building. */
struct BuildingLook {
    const char* m_modelName = nullptr;
    int32_t m_displayId = 0;
    CMapEntity* m_mapObject = nullptr;
    bool m_loading = false;
    bool m_animate = false; // it comes up from the ground
};

/** Of a building that breaks and is built again. */
struct BuildingState {
    BuildingLook m_looks[NUM_DESTRUCTIBLE_STATES];
    int32_t m_previousLook = -1;
    float m_baseZ = 0.0f;
    uint32_t m_animStartTime = 0;
    uint32_t m_animDuration = 0;
    CMapEntity* m_rebuildEffect = nullptr;
    CMapEntity* m_baseCollision = nullptr; // what one walks on while it is built again
    float m_sinkDepth = 0.0f;
    float m_previousSinkDepth = 0.0f;
    SI2SoundHandle m_sound;
    CDestructibleProxy m_proxy{};
    const DestructibleModelDataRec* m_modelData = nullptr;
    bool m_loadPending = true;
    bool m_animating = false;
};

/** The way of a lift: the keys of its entry, in the order of their times, and where it is among them. */
struct LiftWay {
    const TransportAnimationRec* m_moves = nullptr;
    uint32_t m_moveCount = 0;
    uint32_t m_currentMove = 0;
    const TransportRotationRec* m_turns = nullptr;
    uint32_t m_turnCount = 0;
    uint32_t m_currentTurn = 0;
    uint32_t m_lastSequence;
    uint32_t m_stateChangeTime = 0;
    uint32_t m_stateChangeSequenceTime = 0;

    LiftWay();
};

/** The way of a ship: a taxi path. */
struct ShipWay {
    ShipPath m_path;
    uint32_t m_currentLeg = 0;
};

/** Of what carries passengers. The trap door is one that has no way. */
struct PlatformState {
    TSExplicitList<CPassenger, offsetof(CPassenger, m_link)> m_passengers;
    MovingTransport m_moving; // its place among those the movement moves at each frame
    C3Vector m_position;
    float m_speed = 0.0f;
    uint32_t m_pathTime = 0;
    bool m_mapObjectReady = false;
    int32_t m_currentState = -1; // of a ship, the animation it plays
    uint32_t m_transportUpdateTime = 0;
    std::variant<std::monostate, LiftWay, ShipWay> m_way;

    explicit PlatformState(CGObject_C* object) : m_moving(object), m_position(0.0f, 0.0f, 0.0f) {}
};

// ---- What the client keeps of every game object

/** What the client keeps of a game object beside the fields the server sends: a box of its entity, from
 *  GameObjects::Born to the end of the object. */
struct GameObjectState : ObjectState {
    CPassenger m_place;
    const GameObjectType* m_type; // the one its field said at its birth: a later change of the field changes nothing
    const GameObjectStats* m_stats = nullptr; // its template, null until the server has sent it
    C44Matrix m_matrix;
    CAaBox m_worldBounds;
    uint32_t m_transportTimeOffset = 0;
    int32_t m_displayState = GAMEOBJECT_DISPLAY_STATE_OPEN;
    int32_t m_pendingAnim = ANIMSTATE_NONE; // to be played when its model is there
    bool m_solid = false; // its model stops who walks
    CM2Model* m_lootEffect = nullptr;
    OBJECT_EFFECT_STATE m_effectAnimState = OBJECT_EFFECT_STATE_INVALID;
    CMapEntity* m_mapObject = nullptr; // of the types that are drawn as an object of the map
    std::variant<std::monostate, AnimatedState, ChairState, DifficultyState, BuildingState, PlatformState> m_own;

    GameObjectState(const WOWGUID& transport, const C3Vector& position, const WOWGUID& owner, const GameObjectType& type) : m_place(transport, position, owner), m_type(&type) {
        this->m_worldBounds.b = C3Vector(0.0f, 0.0f, 0.0f);
        this->m_worldBounds.t = C3Vector(0.0f, 0.0f, 0.0f);
    }
};

inline GameObjectState& GameObject::State() const {
    return static_cast<GameObjectState&>(*this->m_object->m_state);
}

inline const GameObjectType& GameObject::Type() const {
    return *this->State().m_type;
}

template <typename T>
inline T& GameObject::Own() const {
    T* own;

    if constexpr (std::is_same_v<T, LiftWay> || std::is_same_v<T, ShipWay>) {
        own = std::get_if<T>(&this->Own<PlatformState>().m_way);
    } else {
        own = std::get_if<T>(&this->State().m_own);
    }

    STORM_ASSERT(own);
    return *own;
}

// ---- What a type does, where it says nothing else

namespace AnyType {
    void Nothing(GameObject object);
    bool CanBeSolid(GameObject object);
    bool ShouldFadeIn(GameObject object);
    bool CanHighlight(GameObject object);
    bool IsHighlightSuppressed(GameObject object);
    int32_t GetCursor(GameObject object);
    bool CanUse(GameObject object);
    bool CanUseNow(GameObject object, GAME_ERROR_TYPE* error, float* distance, const char** errorText);
    bool CheckRange(GameObject object);
    bool Use(GameObject object);
    void OnUpdateFlags(GameObject object, uint32_t changed);
    void UpdateState(GameObject object, int32_t oldState, int32_t newState);
    int32_t Animate(GameObject object, float elapsed);
    float GetBaseAlpha(GameObject object);
    void HandleAnimEvent(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position);
    bool HandleAnimInterrupted(GameObject object);
    void PlayAnim(GameObject object, uint32_t anim);
    C3Vector GetPosition(GameObject object);
    C3Vector GetRawPosition(GameObject object);
    C3Vector GetNamePosition(GameObject object);
    float GetSpeed(GameObject object);
    void AddPassenger(GameObject object, CPassenger* passenger, int32_t reason);
    bool IsPointInside(GameObject object, const C3Vector& point);
    void PostInit(GameObject object, bool reenable);
    void UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed);
    void UpdateDisplay(GameObject object, uint32_t now);
    void AddToolTipInfo(GameObject object, CGTooltip* tooltip);
    uint32_t GetSequenceTime(GameObject object, uint32_t time);
}

/** What the game objects of one type do, and two values of theirs: one constant table for each type. */
struct GameObjectType {
    uint32_t m_useError; // what is said when its lock stops the character
    float m_interactDistance = GAME_OBJECT_LOOT_DISTANCE;

    void (*m_born)(GameObject object) = &AnyType::Nothing;
    void (*m_dying)(GameObject object) = &AnyType::Nothing;
    void (*m_postInit)(GameObject object, bool reenable) = &AnyType::PostInit;
    void (*m_postInitWithStats)(GameObject object) = &AnyType::Nothing;
    void (*m_disable)(GameObject object) = &AnyType::Nothing;
    void (*m_reenable)(GameObject object) = &AnyType::Nothing;
    void (*m_postReenable)(GameObject object) = &AnyType::Nothing;
    /** Its model has just come. */
    void (*m_modelLoaded)(GameObject object) = &AnyType::Nothing;

    bool (*m_canUse)(GameObject object) = &AnyType::CanUse;
    bool (*m_canUseNow)(GameObject object, GAME_ERROR_TYPE* error, float* distance, const char** errorText) = &AnyType::CanUseNow;
    bool (*m_checkRange)(GameObject object) = &AnyType::CheckRange;
    bool (*m_use)(GameObject object) = &AnyType::Use;
    int32_t (*m_getCursor)(GameObject object) = &AnyType::GetCursor;
    void (*m_startInteraction)(GameObject object) = &AnyType::Nothing;
    void (*m_closeInteraction)(GameObject object) = &AnyType::Nothing;
    void (*m_addToolTipInfo)(GameObject object, CGTooltip* tooltip) = &AnyType::AddToolTipInfo;

    bool (*m_canBeSolid)(GameObject object) = &AnyType::CanBeSolid;
    bool (*m_shouldFadeIn)(GameObject object) = &AnyType::ShouldFadeIn;
    float (*m_getBaseAlpha)(GameObject object) = &AnyType::GetBaseAlpha;
    bool (*m_canHighlight)(GameObject object) = &AnyType::CanHighlight;
    bool (*m_isHighlightSuppressed)(GameObject object) = &AnyType::IsHighlightSuppressed;
    C3Vector (*m_getNamePosition)(GameObject object) = &AnyType::GetNamePosition;
    void (*m_updateDisplay)(GameObject object, uint32_t now) = &AnyType::UpdateDisplay;

    void (*m_onUpdateFlags)(GameObject object, uint32_t changed) = &AnyType::OnUpdateFlags;
    void (*m_onUpdateAnimProgress)(GameObject object) = &AnyType::Nothing;
    void (*m_updateState)(GameObject object, int32_t oldState, int32_t newState) = &AnyType::UpdateState;
    int32_t (*m_animate)(GameObject object, float elapsed) = &AnyType::Animate;
    /** Plays one animation, then what its state shows. */
    void (*m_playAnim)(GameObject object, uint32_t anim) = &AnyType::PlayAnim;
    /** Of an animated type alone: goes to an animation. */
    void (*m_updateAnimState)(GameObject object, uint32_t newState) = &AnyType::PlayAnim;
    void (*m_handleAnimEvent)(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position) = &AnyType::HandleAnimEvent;
    /** An animation ends before its time: false when the object no longer waits for it to go. */
    bool (*m_handleAnimInterrupted)(GameObject object) = &AnyType::HandleAnimInterrupted;
    void (*m_handleAnimFinished)(GameObject object) = &AnyType::Nothing;

    C3Vector (*m_getPosition)(GameObject object) = &AnyType::GetPosition;
    C3Vector (*m_getRawPosition)(GameObject object) = &AnyType::GetRawPosition;
    float (*m_getSpeed)(GameObject object) = &AnyType::GetSpeed;
    void (*m_addPassenger)(GameObject object, CPassenger* passenger, int32_t reason) = &AnyType::AddPassenger;
    bool (*m_isPointInside)(GameObject object, const C3Vector& point) = &AnyType::IsPointInside;
    void (*m_updateMovement)(GameObject object, uint32_t time, uint32_t elapsed) = &AnyType::UpdateMovement;
    uint32_t (*m_getSequenceTime)(GameObject object, uint32_t time) = &AnyType::GetSequenceTime;
};

/** The table of a type, by the value of its field: the one of a type nobody knows does nothing and is not to be used. */
const GameObjectType& GetGameObjectType(int32_t type);
/** The table which stands for the types nobody knows. */
extern const GameObjectType g_unknownObjectType;

// The tables which are a source of their own.
extern const GameObjectType g_mapObjectType;
extern const GameObjectType g_buildingType;
extern const GameObjectType g_liftType;
extern const GameObjectType g_shipType;
extern const GameObjectType g_trapDoorType;

/** What every type that is an animated model does. */
namespace Animated {
    void Born(GameObject object);
    void Dying(GameObject object);
    void PostInit(GameObject object, bool reenable);
    void Disable(GameObject object);
    void ShowState(GameObject object);
    void PostReenable(GameObject object);
    bool ShouldFadeIn(GameObject object);
    void UpdateDisplay(GameObject object, uint32_t now);
    void OnUpdateFlags(GameObject object, uint32_t changed);
    void OnUpdateAnimProgress(GameObject object);
    void UpdateState(GameObject object, int32_t oldState, int32_t newState);
    int32_t Animate(GameObject object, float elapsed);
    void PlayAnim(GameObject object, uint32_t anim);
    void UpdateAnimState(GameObject object, uint32_t newState);
    void HandleAnimEvent(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position);
    bool HandleAnimInterrupted(GameObject object);
    void HandleAnimFinished(GameObject object);

    /** Plays the animation of opening, as when one reads or talks, unless it plays already. */
    void ShowOpening(GameObject object);

    constexpr GameObjectType Table(uint32_t useError, float interactDistance) {
        GameObjectType type{ .m_useError = useError, .m_interactDistance = interactDistance };
        type.m_born = &Born;
        type.m_dying = &Dying;
        type.m_postInit = &PostInit;
        type.m_disable = &Disable;
        type.m_postReenable = &PostReenable;
        type.m_modelLoaded = &ShowState;
        type.m_shouldFadeIn = &ShouldFadeIn;
        type.m_updateDisplay = &UpdateDisplay;
        type.m_onUpdateFlags = &OnUpdateFlags;
        type.m_onUpdateAnimProgress = &OnUpdateAnimProgress;
        type.m_updateState = &UpdateState;
        type.m_animate = &Animate;
        type.m_playAnim = &PlayAnim;
        type.m_updateAnimState = &UpdateAnimState;
        type.m_handleAnimEvent = &HandleAnimEvent;
        type.m_handleAnimInterrupted = &HandleAnimInterrupted;
        type.m_handleAnimFinished = &HandleAnimFinished;
        return type;
    }
}

/** What every type that is drawn as an object of the map does. */
namespace MapObject {
    void Create(GameObject object);
    void Destroy(GameObject object);
    bool No(GameObject object);
    /** Goes from the animation of a change to the one of what it leads to. */
    void SequenceFinished(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);

    constexpr GameObjectType Table(uint32_t useError) {
        GameObjectType type{ .m_useError = useError };
        type.m_dying = &Destroy;
        type.m_postInitWithStats = &Create;
        type.m_disable = &Destroy;
        type.m_postReenable = &Create;
        type.m_canBeSolid = &No;
        type.m_canHighlight = &No;
        type.m_canUse = &No;
        return type;
    }
}

/** The model of a display as an object of the map, where the game object stands. */
CMapEntity* CreateMapObject(GameObject object, uint64_t guid);
/** Plays `anim` at once, or when the model is there. */
void PlayAnimOrWait(GameObject object, int32_t anim);
/** The sounds and the shakes an animation of the model of a display asks for. A sound that lasts goes in `sound`. */
void ProcessAnimEvent(uint32_t eventId, uint32_t displayId, uint32_t data, const C3Vector& position, SI2SoundHandle* sound);
/** The effects of the object that go with an animation. */
void UpdateEffectAnimState(GameObject object, uint32_t anim);
