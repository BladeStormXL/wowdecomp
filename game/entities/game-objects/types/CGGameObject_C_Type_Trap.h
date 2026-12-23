#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_CGGAMEOBJECT_C_TYPE_TRAP_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_CGGAMEOBJECT_C_TYPE_TRAP_H

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Trap : public CGGameObject_C_TypeAnimated {
    public:
    CGGameObject_C_Type_Trap(CGGameObject_C* owner);
};

#endif
