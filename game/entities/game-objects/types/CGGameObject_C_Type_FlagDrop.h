#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_FlagDrop : public CGGameObject_C_TypeAnimated {
    public:
    CGGameObject_C_Type_FlagDrop(CGGameObject_C* owner);
};
