#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_MapObj : public CGGameObject_C_Type_WorldObj {
    public:
    CGGameObject_C_Type_MapObj(CGGameObject_C* owner);
};
