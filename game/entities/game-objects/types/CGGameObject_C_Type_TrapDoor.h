#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_TrapDoor : public CGGameObject_C_Type_TransportBase {
    public:
    virtual void UpdateState(int32_t oldState, int32_t newState);
    virtual void PostInitWithStats();
    virtual void PostReenable();
    virtual void UpdateMovement(uint32_t time, uint32_t elapsed);

    CGGameObject_C_Type_TrapDoor(CGGameObject_C* owner);
};
