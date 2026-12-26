#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellChainEffectsRec {
    public:
    enum CHAIN_EFFECT_FLAGS : int32_t {
        USE_FIXED_JOINT_COUNT = 0x1,
        USE_HIERARCHICAL_POINTS = 0x2,
        JOINT_JUMP = 0x4,
        HELICAL_WAVE = 0x8,
        FLICKER = 0x10,
        PULSE = 0x20,
        LOOP_PULSE = 0x40,
        UNKNOWN_80 = 0x80,
        SCALE_TEXTURE_BY_LENGTH = 0x100,
        OFFSET_TEXTURE_BY_LENGTH = 0x200,
        USE_DEFINED_WAVE_PHASE = 0x400,
    };

    int32_t m_ID;
    float m_AvgSegLen;
    float m_Width;
    float m_NoiseScale;
    float m_TexCoordScale;
    int32_t m_SegDuration;
    int32_t m_SegDelay;
    const char* m_texture;
    int32_t m_flags;
    int32_t m_jointCount;
    float m_jointOffsetRadius;
    int32_t m_jointsPerMinorJoint;
    int32_t m_minorJointsPerMajorJoint;
    float m_minorJointScale;
    float m_majorJointScale;
    float m_jointMoveSpeed;
    float m_jointSmoothness;
    float m_minDurationBetweenJointJumps;
    float m_maxDurationBetweenJointJumps;
    float m_waveHeight;
    float m_waveFreq;
    float m_waveSpeed;
    float m_minWaveAngle;
    float m_maxWaveAngle;
    float m_minWaveSpin;
    float m_maxWaveSpin;
    float m_arcHeight;
    float m_minArcAngle;
    float m_maxArcAngle;
    float m_minArcSpin;
    float m_maxArcSpin;
    float m_delayBetweenEffects;
    float m_minFlickerOnDuration;
    float m_maxFlickerOnDuration;
    float m_minFlickerOffDuration;
    float m_maxFlickerOffDuration;
    float m_pulseSpeed;
    float m_pulseOnLength;
    float m_pulseFadeLength;
    int8_t m_alpha;
    int8_t m_red;
    int8_t m_green;
    int8_t m_blue;
    int8_t m_blendMode;
    const char* m_combo;
    int32_t m_renderLayer;
    float m_textureLength;
    float m_wavePhase;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellChainEffects.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellChainEffectsRec::m_ID),
            &SpellChainEffectsRec::m_AvgSegLen,
            &SpellChainEffectsRec::m_Width,
            &SpellChainEffectsRec::m_NoiseScale,
            &SpellChainEffectsRec::m_TexCoordScale,
            &SpellChainEffectsRec::m_SegDuration,
            &SpellChainEffectsRec::m_SegDelay,
            &SpellChainEffectsRec::m_texture,
            &SpellChainEffectsRec::m_flags,
            &SpellChainEffectsRec::m_jointCount,
            &SpellChainEffectsRec::m_jointOffsetRadius,
            &SpellChainEffectsRec::m_jointsPerMinorJoint,
            &SpellChainEffectsRec::m_minorJointsPerMajorJoint,
            &SpellChainEffectsRec::m_minorJointScale,
            &SpellChainEffectsRec::m_majorJointScale,
            &SpellChainEffectsRec::m_jointMoveSpeed,
            &SpellChainEffectsRec::m_jointSmoothness,
            &SpellChainEffectsRec::m_minDurationBetweenJointJumps,
            &SpellChainEffectsRec::m_maxDurationBetweenJointJumps,
            &SpellChainEffectsRec::m_waveHeight,
            &SpellChainEffectsRec::m_waveFreq,
            &SpellChainEffectsRec::m_waveSpeed,
            &SpellChainEffectsRec::m_minWaveAngle,
            &SpellChainEffectsRec::m_maxWaveAngle,
            &SpellChainEffectsRec::m_minWaveSpin,
            &SpellChainEffectsRec::m_maxWaveSpin,
            &SpellChainEffectsRec::m_arcHeight,
            &SpellChainEffectsRec::m_minArcAngle,
            &SpellChainEffectsRec::m_maxArcAngle,
            &SpellChainEffectsRec::m_minArcSpin,
            &SpellChainEffectsRec::m_maxArcSpin,
            &SpellChainEffectsRec::m_delayBetweenEffects,
            &SpellChainEffectsRec::m_minFlickerOnDuration,
            &SpellChainEffectsRec::m_maxFlickerOnDuration,
            &SpellChainEffectsRec::m_minFlickerOffDuration,
            &SpellChainEffectsRec::m_maxFlickerOffDuration,
            &SpellChainEffectsRec::m_pulseSpeed,
            &SpellChainEffectsRec::m_pulseOnLength,
            &SpellChainEffectsRec::m_pulseFadeLength,
            &SpellChainEffectsRec::m_alpha,
            &SpellChainEffectsRec::m_red,
            &SpellChainEffectsRec::m_green,
            &SpellChainEffectsRec::m_blue,
            &SpellChainEffectsRec::m_blendMode,
            &SpellChainEffectsRec::m_combo,
            &SpellChainEffectsRec::m_renderLayer,
            &SpellChainEffectsRec::m_textureLength,
            &SpellChainEffectsRec::m_wavePhase);
    }
};
