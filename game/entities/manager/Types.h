#ifndef WOW_SOURCE_OBJECTMGRCLIENT_TYPES_H
#define WOW_SOURCE_OBJECTMGRCLIENT_TYPES_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

class CGGameObject_C;
class CGObject_C;
class CGPlayer_C;
class CGUnit_C;
class ObjectMgr;

union CGObjectUnion {
    CGObject_C* m_obj;
    CGUnit_C* m_unit;
    CGPlayer_C* m_player;
    CGGameObject_C* m_gameObject;
};

enum TypeID {
    TYPEID_OBJECT = 0,
    TYPEID_ITEM = 1,
    TYPEID_CONTAINER = 2,
    TYPEID_UNIT = 3,
    TYPEID_PLAYER = 4,
    TYPEID_GAMEOBJECT = 5,
    TYPEID_DYNAMICOBJECT = 6,
    TYPEID_CORPSE = 7,
    NUM_TYPEIDS = 8,
};

struct WowTlsBlock {
    uint32_t m_tlsStart;
    uint32_t m_unused04;
    ObjectMgr* m_pObjMgr;
    uint32_t unknown_000C;
    WOWGUID m_loginCharacterGuid;
};

#endif
