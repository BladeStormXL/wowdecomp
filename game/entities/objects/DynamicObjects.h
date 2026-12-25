#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/movement/Passenger.h"
#include "game/entities/objects/DynamicObject.h"
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/objects/Object_C.h"
#include "game/sound/SoundInterface2.h"

struct BlizzardObject;
struct CClientObjCreate;

/** What the client keeps of a dynamic object beside the fields the server sends: a box of its entity, from
 *  DynamicObjects::Born to the end of the object. It does not move: the object and its transport point at the place. */
struct DynamicObjectState : ObjectState {
    CPassenger m_place;
    bool m_holds = false;     // its model has a sequence to hold once it was born
    bool m_inTransit = false; // the spell that leaves it still flies there: nothing of it shows
    float m_scale = 1.0f;     // from the radius the server says and the size of its model
    BlizzardObject* m_blizzard = nullptr; // what falls on it from the sky
    SI2SoundHandle m_sound;

    DynamicObjectState(const WOWGUID& transport, const C3Vector& position, const WOWGUID& owner) : m_place(transport, position, owner) {}
};

/**
 * A dynamic object in the world of the client, or none: what a spell leaves on the ground, or a place its caster looks
 * from. It is as good as the object behind it: valid until the object goes.
 */
class DynamicObject {
    public:
    DynamicObject() = default;

    /** The dynamic object with this GUID; none when it is not there or is something else. */
    static DynamicObject Find(WOWGUID guid);
    /** The object itself when it is a dynamic one. */
    static DynamicObject From(CGObject_C* object);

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
    CGDynamicObjectData& Fields() const {
        return static_cast<DynamicObjectFields*>(this->m_object->m_obj)->m_dynamicObject;
    }

    DynamicObjectState& State() const {
        return static_cast<DynamicObjectState&>(*this->m_object->m_state);
    }

    private:
    explicit DynamicObject(CGObject_C* object) : m_object(object) {}

    CGObject_C* m_object = nullptr;
};

/** What is done with dynamic objects. An `area` is one that is there. */
namespace DynamicObjects {
    /** What a dynamic object does otherwise than the other objects. */
    extern const ObjectBehaviour g_behaviour;

    // ---- Its life, as the object manager calls it: the object and its fields are there in each of them.

    void Born(CGObject_C* object, const CClientObjCreate& create);
    void PostInit(DynamicObject area, uint32_t time, const CClientObjCreate& create, bool reenable);
    /** Before the destructor of the object: what it shows and sounds ends, and what the client keeps of it goes. */
    void Dying(DynamicObject area);

    /** Once a frame: shows what waited for the spell to land. */
    void UpdateDisplay(DynamicObject area);
}
