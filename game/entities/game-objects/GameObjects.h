#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/game-objects/GameObject.h"
#include "game/entities/game-objects/GameObjectDef.h"
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"

class CAaBox;
class CGTooltip;
class CGUnit_C;
class CMapBaseObj;
class Item;
class GameObjectStats;
class LockRec;
class ShipPath;
struct CClientObjCreate;
struct GameObjectState;
struct GameObjectType;
enum LOCK_ACTION : int32_t;

/** What a game object shows, as the server says it in its fields. The animation it plays to get there is another thing. */
enum GAMEOBJECT_DISPLAY_STATE : int32_t {
    GAMEOBJECT_DISPLAY_STATE_OPEN = 0,
    GAMEOBJECT_DISPLAY_STATE_CLOSED = 1,
    GAMEOBJECT_DISPLAY_STATE_DESTROYED = 2,
};

/**
 * A game object in the world of the client, or none: what a function takes and gives back. A door, a chest, a chair, a
 * ship: its type says what it does. It is as good as the object behind it: valid until the object goes. What outlives
 * a call keeps the GUID and asks again.
 */
class GameObject {
    public:
    GameObject() = default;

    /** The game object with this GUID; none when it is not there or is something else. */
    static GameObject Find(WOWGUID guid);
    /** The object itself when it is a game object. */
    static GameObject From(CGObject_C* object);

    explicit operator bool() const {
        return this->m_object != nullptr;
    }

    CGObject_C* Object() const {
        return this->m_object;
    }

    WOWGUID Guid() const {
        return this->m_object->m_obj->m_guid;
    }

    /** The entry of its template. */
    uint32_t Entry() const {
        return this->m_object->m_obj->m_entryID;
    }

    /** The fields the server sends. */
    CGGameObjectData& Fields() const {
        return static_cast<GameObjectFields*>(this->m_object->m_obj)->m_gameObject;
    }

    /** What the client keeps of it beside its fields, and what its type does: for the functions of the game objects. */
    GameObjectState& State() const;
    const GameObjectType& Type() const;
    /** What the client keeps for its type alone. */
    template <typename T>
    T& Own() const;

    private:
    explicit GameObject(CGObject_C* object) : m_object(object) {}

    CGObject_C* m_object = nullptr;
};

/** What is done with game objects and asked of them. An `object` is one that is there. */
namespace GameObjects {
    void Initialize();
    void Shutdown();

    /** What a game object does otherwise than the other objects. */
    extern const ObjectBehaviour g_behaviour;

    // ---- The life of a game object, as the object manager calls it: the object and its fields are there in each of them.

    void Born(CGObject_C* object, uint32_t time, const CClientObjCreate& create);
    void PostInit(GameObject object, uint32_t time, const CClientObjCreate& create, bool reenable);
    /** Before the destructor of the object: what the client keeps of the game object goes. */
    void Dying(GameObject object);

    // ---- What its template says. All of it is empty until the server has sent it.

    const char* GetName(GameObject object);
    const char* GetOpenText(GameObject object);
    const char* GetCloseText(GameObject object);
    /** The whole template; null before. */
    const GameObjectStats* GetTemplate(GameObject object);
    /** The value of one of CGameObjectDef::PROPERTY_ID, 0 for a type which has no such value. */
    uint32_t GetProperty(GameObject object, int32_t property);
    int32_t GetPageTextID(GameObject object);
    int32_t GetPageTextLanguage(GameObject object);
    int32_t GetPageTextMaterial(GameObject object);
    LockRec* GetLockRec(GameObject object);
    bool IsUsableInCombat(GameObject object);
    bool IsUsableMounted(GameObject object);
    bool IsUsableWhileImmune(GameObject object);
    bool IsCreatorOnlyUse(GameObject object);

    // ---- Its use

    /** It is something the character can use, wherever it stands. */
    bool CanUse(GameObject object);
    /** The character can use it at once. To ask only of one it can use. */
    bool CanUseNow(GameObject object);
    /** Uses it, or walks to it, or says why not. */
    void Use(GameObject object);
    bool CheckRange(GameObject object);
    float GetInteractDistanceSquared(GameObject object);
    /** The conversation, the text or the mail opens and closes: some types show it. */
    void StartInteraction(GameObject object);
    void CloseInteraction(GameObject object);
    /**
     * It has a lock which the character cannot open. What opens it, or would with more skill, goes in what is given:
     * the spell, its skill and the one it takes, the key and the entry of the lock.
     */
    bool IsLocked(GameObject object, int32_t* spellId, int32_t* skillValue, int32_t* requiredSkill, Item* key, uint32_t* entry);
    bool IsValidOpenAction(GameObject object, LOCK_ACTION action);
    bool IsValidTargetForSpell(GameObject object, const WOWGUID& item, int32_t spellId);
    UNIT_REACTION GetReaction(GameObject object, const CGUnit_C* unit);

    // ---- How it shows

    int32_t GetDisplayState(GameObject object);
    void SetDisplayState(GameObject object, int32_t state);
    void UpdateDisplay(GameObject object, uint32_t now);
    void PlayCustomAnim(GameObject object, uint32_t anim);
    /** The cursor over it, 0 when it is not to be used. */
    int32_t GetCursor(GameObject object);
    void GetCursorFile(GameObject object, char* buffer, uint32_t size);
    void AddToolTipInfo(GameObject object, CGTooltip* tooltip);
    bool IsTracked(GameObject object);
    /** It glows without the mouse: because the server says so or because the character tracks it. */
    void CheckForPassiveHighlight(GameObject object);
    void AddWorldDamageText(GameObject object, int32_t amount);
    void AddWorldHealingText(GameObject object, int32_t amount);
    CAaBox GetWorldBounds(GameObject object);

    // ---- What carries passengers

    void UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed);
    /** The time of its round at a time of the client. */
    uint32_t GetSequenceTime(GameObject object, uint32_t time);
    /** The time of its round at its last move. */
    uint32_t GetTransportUpdateTime(GameObject object);
    /** What the server's clock is ahead of the client's, for its rounds. */
    uint32_t GetTransportTimeOffset(GameObject object);
    void SetTransportTimeOffset(GameObject object, uint32_t offset);
    /** The world object it is drawn as, null for a type that is a model or before it is made. */
    CMapBaseObj* GetMapObject(GameObject object);
    /** The way of a ship, null for the other types. */
    ShipPath* GetShipPath(GameObject object);
}
