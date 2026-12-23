#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_QuestGiver : public CGGameObject_C_TypeAnimated {
    public:
    int32_t CanChangeCursor() const override;
    void StartInteraction() override;
    void CloseInteraction() override;

    CGGameObject_C_Type_QuestGiver(CGGameObject_C* owner);
};
