#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_CGGAMEOBJECT_C_TYPE_BINDER_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_CGGAMEOBJECT_C_TYPE_BINDER_H

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Binder : public CGGameObject_C_TypeBase {
    public:
    CGGameObject_C_Type_Binder(CGGameObject_C* owner);
};

#endif
