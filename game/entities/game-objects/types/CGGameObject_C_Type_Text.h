#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Text : public CGGameObject_C_TypeAnimated {
    public:
    virtual int32_t CanChangeCursor() const;
    virtual bool Use();
    virtual void PostInitWithStats();
    virtual void StartInteraction();
    virtual void CloseInteraction();

    CGGameObject_C_Type_Text(CGGameObject_C* owner);
};
