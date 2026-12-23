#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Mailbox : public CGGameObject_C_TypeAnimated {
    public:
    int32_t CanChangeCursor() const override;
    bool Use() override;
    void StartInteraction() override;

    CGGameObject_C_Type_Mailbox(CGGameObject_C* owner);
};
