#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_AuraGenerator : public CGGameObject_C_TypeAnimated {
    public:
    bool CanHighlight() const override;
    bool CanUse() const override;

    CGGameObject_C_Type_AuraGenerator(CGGameObject_C* owner);
};
