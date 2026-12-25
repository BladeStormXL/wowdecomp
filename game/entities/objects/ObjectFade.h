#pragma once

#include <cstdint>

/**
 * How opaque an object is drawn, and the fade it is in. Every object has this box from its constructor to the end of its
 * destructor: the pass that draws reads it for each visible object in each frame, through the pointer the object keeps.
 * Alphas go from 0 to 255; times are those of the frame clock, in milliseconds.
 */
struct ObjectFade {
    uint32_t m_fadeStartTime = 0;
    uint32_t m_fadeDuration = 0; // 0 while no fade runs
    uint8_t m_alpha = 0;
    uint8_t m_fadeStartAlpha = 0;
    uint8_t m_fadeEndAlpha = 0;
    uint8_t m_alphaScale = 0xFF; // the most the object may show: a passenger takes it from its vehicle

    // Units only.
    uint8_t m_skipMountAlpha = 0; // the aura that fades the unit leaves its mount opaque
    uint8_t m_proceduralFadeAlpha = 0xFF;
    uint32_t m_proceduralFadeType = 0;
    uint32_t m_proceduralFadeStart = 0; // 0 while the unit is in no fade of a spell visual
    uint32_t m_proceduralFadeDuration = 0;
    uint32_t m_proceduralFadeEndAlpha = 0;
};
