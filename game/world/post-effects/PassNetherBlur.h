#ifndef WOW_SOURCE_GAME_GAMECLIENT_PASSNETHERBLUR_H
#define WOW_SOURCE_GAME_GAMECLIENT_PASSNETHERBLUR_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/post-effects/FFX.h"
#include "engine/math/crandom.h"

class CGxShader;

class PassNetherBlur : public FFX::Pass {
    public:
    enum NOISE_TABLE_ROLE : uint32_t {
        BLEND_FROM = 0,
        BLEND_TO = 1,
        REGENERATE = 2,
        ROLE_COUNT = 3,
    };

    uint32_t m_useRect;
    float m_noise[NOISE_TABLE_ROLE::ROLE_COUNT][36];
    float m_blendedNoise[36];
    float* m_noiseTables[NOISE_TABLE_ROLE::ROLE_COUNT];
    float m_noiseBlend;
    CRndSeed m_seed;
    CGxShader* m_vertexShader;
    CGxShader* m_pixelShaders[2];

    ~PassNetherBlur() override;
    bool Valid() override;
    void Execute() override;

    PassNetherBlur(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
};

class PassNetherCombine : public FFX::Pass {
    public:
    uint32_t m_useRect;
    CGxShader* m_pixelShaders[2];
    float m_fade;

    ~PassNetherCombine() override;
    bool Valid() override;
    void Execute() override;

    PassNetherCombine(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
};

#endif
