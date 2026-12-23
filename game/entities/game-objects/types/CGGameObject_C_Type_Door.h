#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_Door : public CGGameObject_C_TypeAnimated {
    public:
    bool CanBeSolid() const override;
    void UpdateAnimState(uint32_t newState) override;
    virtual bool CanUseNow(GAME_ERROR_TYPE* error, float* distance) const;

    CGGameObject_C_Type_Door(CGGameObject_C* owner);
    bool CheckPropState() const;
};
