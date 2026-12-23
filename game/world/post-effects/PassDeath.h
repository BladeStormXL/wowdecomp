#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/graphics/post-effects/FFX.h"

class CGxShader;

class PassDeath : public FFX::Pass {
    public:
    enum SHADER_SELECTION : int32_t {
        PRIMARY_VARIANT = 0,
        RECTANGLE_PERMUTATION = 1,
        VARIANT_CAPACITY = 2,
    };

    SHADER_SELECTION m_useRect;
    CGxShader* m_shaders[SHADER_SELECTION::VARIANT_CAPACITY];

    ~PassDeath() override;
    bool Valid() override;
    void Execute() override;

    PassDeath(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
};
