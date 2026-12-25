#pragma once

#include <cstdint>
#include "game/entities/units/Types.h"

class CM2Model;
struct MountTransitionObject;

/**
 * What a unit keeps of its mount. A unit has no such box on foot: it has one while the server gives it a mount display,
 * while the model of a mount is still there, while a mount appears under it by the visual of a spell, and while an aura
 * gives it another way to sit.
 */
struct UnitMount {
    CM2Model* m_model = nullptr; // the unit holds one reference; its own model hangs on it
    float m_scale = 1.0f;        // of the display of the mount, set when its model is made
    int32_t m_displayId = 0;
    const MountTransitionObject* m_transitionObject = nullptr; // the mount that appears, while it does
    uint32_t m_transitionSpellId = 0;                          // the spell whose cast ends that
    int32_t m_footprintTextureId = 0;
    float m_footprintLength = 0.0f;
    float m_footprintWidth = 0.0f;
    int32_t m_animBehaviorId = ANIM_MOUNT; // how the rider sits

    bool OnFoot() const {
        return !this->m_model && !this->m_displayId && !this->m_transitionObject && !this->m_transitionSpellId && this->m_animBehaviorId == ANIM_MOUNT;
    }
};
