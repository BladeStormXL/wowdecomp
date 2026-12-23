#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Text : public CGGameObject_C_TypeAnimated {
    public:
    int32_t CanChangeCursor() const override;
    bool Use() override;
    void PostInitWithStats() override;
    void StartInteraction() override;
    void CloseInteraction() override;

    CGGameObject_C_Type_Text(CGGameObject_C* owner);
};
