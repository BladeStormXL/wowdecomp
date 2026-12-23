#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/game-objects/GameObject_C.h"

class CGGameObject_C_Type_DungeonDifficulty : public CGGameObject_C_TypeBase {
    public:
    SI2SoundHandle m_sound;

    ~CGGameObject_C_Type_DungeonDifficulty() override;
    bool CanUse() const override;
    float GetBaseAlpha() const override;
    void HandleAnimEvent(uint32_t eventId, uint32_t data, const C3Vector& position, uint32_t time) override;
    void UpdateDisplay(uint32_t now) override;

    CGGameObject_C_Type_DungeonDifficulty(CGGameObject_C* owner);
    int32_t GetMapID() const;
    int32_t GetDifficulty() const;
};
