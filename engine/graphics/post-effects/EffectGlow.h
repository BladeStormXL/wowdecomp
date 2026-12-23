#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/graphics/post-effects/FFX.h"

class EffectGlow : public FFX::Effect {
    public:
    enum {
        NUM_PARAMS = 3,
    };

    enum PASS_STAGE : uint32_t {
        DOWNSAMPLE_PASS = 0,
        BLUR_PASS = 1,
        COMBINE_PASS = 2,
        PASS_COUNT = 3,
    };

    enum PASS_SEQUENCE : int32_t {
        STANDARD_PASSES = 0,
        ALTERNATE_PASSES = 1,
    };

    TSGrowableArray<FFX::Pass*> m_altPasses;
    PASS_SEQUENCE m_mode;

    ~EffectGlow() override;
    bool Valid() override;
    void Execute() override;
    void SetParameters(int32_t count, const int32_t* params) override;

    EffectGlow();
};
