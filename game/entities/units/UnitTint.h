#pragma once

#include <cstdint>
#include "engine/math/CImVector.h"

/**
 * The colour a unit flashes with: the model takes it at once, or after a delay, then loses it little by little. A unit
 * has no such box while it does not flash. Times are those of the frame clock, in milliseconds.
 */
struct UnitTint {
    uint32_t m_flashStartTime = 0;
    CImVector m_flashColor;
    uint32_t m_flashDelay = 0;
    uint32_t m_flashDuration = 0;
};
