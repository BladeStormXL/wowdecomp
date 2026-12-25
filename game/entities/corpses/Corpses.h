#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/corpses/Corpse.h"
#include "game/entities/movement/Passenger.h"
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/objects/Object_C.h"

class CCharacterComponent;
class CM2Model;
struct CClientObjCreate;

/** What the client keeps of a corpse beside the fields the server sends: a box of its entity, from Corpses::Born to the
 *  end of the object. It does not move: the object and its transport point at the place. */
struct CorpseState : ObjectState {
    CPassenger m_place;
    CCharacterComponent* m_component = nullptr; // its skin and its clothes, null for bones and for a creature
    C3Vector m_groundNormal = { 0.0f, 0.0f, 1.0f }; // the way up of the ground under it
    bool m_groundNormalKnown = false;
    bool m_drowned = false; // it lies under water
    float m_selectionRadius = 0.0f;
    CM2Model* m_lootEffect = nullptr; // what shows it can be looted

    CorpseState(const WOWGUID& transport, const C3Vector& position, const WOWGUID& owner) : m_place(transport, position, owner) {}
};

/**
 * A corpse in the world of the client, or none: what a function takes and gives back. It is as good as the object
 * behind it: valid until the object goes.
 */
class Corpse {
    public:
    Corpse() = default;

    /** The corpse with this GUID; none when it is not there or is something else. */
    static Corpse Find(WOWGUID guid);
    /** The object itself when it is a corpse. */
    static Corpse From(CGObject_C* object);

    explicit operator bool() const {
        return this->m_object != nullptr;
    }

    CGObject_C* Object() const {
        return this->m_object;
    }

    WOWGUID Guid() const {
        return this->m_object->m_obj->m_guid;
    }

    /** The fields the server sends. */
    CGCorpseData& Fields() const {
        return static_cast<CorpseFields*>(this->m_object->m_obj)->m_corpse;
    }

    CorpseState& State() const {
        return static_cast<CorpseState&>(*this->m_object->m_state);
    }

    private:
    explicit Corpse(CGObject_C* object) : m_object(object) {}

    CGObject_C* m_object = nullptr;
};

/** What is done with corpses and asked of them. A `corpse` is one that is there. */
namespace Corpses {
    void Initialize();

    /** What a corpse does otherwise than the other objects. */
    extern const ObjectBehaviour g_behaviour;

    // ---- The life of a corpse, as the object manager calls it: the object and its fields are there in each of them.

    void Born(CGObject_C* object, const CClientObjCreate& create);
    void PostInit(Corpse corpse, uint32_t time, const CClientObjCreate& create, bool reenable);
    /** Before the destructor of the object: what the client keeps of the corpse goes. */
    void Dying(Corpse corpse);

    uint32_t GetFactionTemplate(Corpse corpse);
    /** The picture of its display, null without one. */
    const char* GetPortraitTexture(Corpse corpse);
}
