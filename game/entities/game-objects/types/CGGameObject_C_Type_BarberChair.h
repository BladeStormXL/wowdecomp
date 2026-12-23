#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Chair.h"

class CGGameObject_C_Type_BarberChair : public CGGameObject_C_Type_Chair {
    public:
    bool CanUseNow(GAME_ERROR_TYPE* error, float* distance, const char** errorText) const override;
    uint32_t GetNumSlots() const override;

    CGGameObject_C_Type_BarberChair(CGGameObject_C* owner);
};
