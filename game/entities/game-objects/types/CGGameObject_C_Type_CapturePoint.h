#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_CapturePoint : public CGGameObject_C_TypeAnimated {
    public:
    bool CanHighlight() const override;
    bool CanUse() const override;
    void PostInitWithStats() override;
    void Reenable() override;
    void Disable() override;

    CGGameObject_C_Type_CapturePoint(CGGameObject_C* owner);
};
