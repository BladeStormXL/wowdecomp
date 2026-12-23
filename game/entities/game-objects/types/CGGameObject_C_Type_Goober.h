#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Goober : public CGGameObject_C_TypeAnimated {
    public:
    CGGameObject_C_Type_Goober(CGGameObject_C* owner);
};
