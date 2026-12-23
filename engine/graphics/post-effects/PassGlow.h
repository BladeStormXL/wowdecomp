#ifndef ENGINE_SOURCE_FFX_PASSGLOW_H
#define ENGINE_SOURCE_FFX_PASSGLOW_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/post-effects/FFX.h"

class CGxShader;

class PassGlowBase : public FFX::Pass {
    public:
    CImVector m_color;

    PassGlowBase(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
};

class PassGlow : public PassGlowBase {
    public:
    FFX::SHADER_TEXCOORD m_shaderIndex;
    CGxShader* m_shaders[FFX::SHADER_TEXCOORD::TEXCOORD_COUNT];

    ~PassGlow() override;
    bool Valid() override;
    void Execute() override;

    PassGlow(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
};

#endif
