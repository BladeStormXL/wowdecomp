#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/graphics/post-effects/FFX.h"

class EffectDeath : public FFX::Effect {
    public:
    ~EffectDeath() override;

    EffectDeath();
};

class EffectNetherWorld : public FFX::Effect {
    public:
    enum PASS_STAGE : uint32_t {
        BLUR_PASS = 0,
        COMBINE_PASS = 1,
        PASS_COUNT = 2,
    };

    ~EffectNetherWorld() override;
    void End() override;

    EffectNetherWorld();
};

class EffectSwirlingFog : public FFX::Effect {
    public:
    enum PASS_STAGE : uint32_t {
        SEED_PASS = 0,
        PROPAGATION_PASS = 1,
        COMBINE_PASS = 2,
        PASS_COUNT = 3,
    };

    FFX::Tex m_fogTex;
    FFX::Tex m_seedTex;

    ~EffectSwirlingFog() override;
    void SetParameters(int32_t count, const int32_t* params) override;

    EffectSwirlingFog();
    void Reset();
};
