#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_QuestGiver : public CGGameObject_C_TypeAnimated {
    public:
    virtual int32_t CanChangeCursor() const;
    virtual void StartInteraction();
    virtual void CloseInteraction();

    CGGameObject_C_Type_QuestGiver(CGGameObject_C* owner);
};
