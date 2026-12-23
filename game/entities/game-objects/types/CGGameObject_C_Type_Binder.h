#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Binder : public CGGameObject_C_TypeBase {
    public:
    CGGameObject_C_Type_Binder(CGGameObject_C* owner);
};
