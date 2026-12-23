#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_CapturePoint : public CGGameObject_C_TypeAnimated {
    public:
    virtual bool CanHighlight() const;
    virtual bool CanUse() const;
    virtual void PostInitWithStats();
    virtual void Reenable();
    virtual void Disable();

    CGGameObject_C_Type_CapturePoint(CGGameObject_C* owner);
};
