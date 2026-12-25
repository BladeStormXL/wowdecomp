#pragma once

#include <cstdint>

enum UNIT_FACING_CONSTANTS : uint32_t {
    NUM_SAVED_FACING_DELTAS = 4,
};

class CSmoothAngle {
    public:
    float m_value;
    float m_velocity;

    void Chase(const float* target, float rate, float elapsed);
};

/**
 * The way a unit is shown to face, which follows the way it faces without a jump: the facing its model is drawn with,
 * the one it chases, the last turns, and the smooth pitch and roll of a unit that swims or flies. Every unit has one,
 * from its constructor to the end of its destructor. Angles are radians; the time is the millisecond clock.
 */
struct UnitFacing {
    float m_smoothFacing = 0.0f;
    float m_smoothSwimPitch = 0.0f;
    float m_smoothSwimRoll = 0.0f;
    float m_smoothFacingTarget = 0.0f;
    float m_renderFacing = 0.0f;
    float m_facingVelocity = 0.0f;
    float m_facingBlend = 1.0f;
    CSmoothAngle m_smoothTarget = {};
    float m_turnDelta[NUM_SAVED_FACING_DELTAS] = {};
    float m_scriptedFacing = 0.0f;
    uint32_t m_lastTurnTimeMs = 0;
};
