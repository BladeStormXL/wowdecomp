#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

constexpr uint32_t MAX_CHAIR_SLOTS = 5;

void GenerateChairPoints(const C44Matrix& matrix, uint32_t slots, C3Vector* out, float offset);

class CGGameObject_C_Type_Chair : public CGGameObject_C_TypeBase {
    public:
    C3Vector m_slots[MAX_CHAIR_SLOTS];

    bool CanUse() const override;
    bool CanUseNow(GAME_ERROR_TYPE* error, float* distance, const char** errorText) const override;
    void PostInitWithStats() override;
    virtual uint32_t GetNumSlots() const;

    CGGameObject_C_Type_Chair(CGGameObject_C* owner);
};
