#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Button : public CGGameObject_C_TypeAnimated {
    public:
    CGGameObject_C_Type_Button(CGGameObject_C* owner);
};
