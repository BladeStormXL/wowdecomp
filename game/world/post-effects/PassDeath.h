#ifndef WOW_SOURCE_GAME_GAMECLIENT_PASSDEATH_H
#define WOW_SOURCE_GAME_GAMECLIENT_PASSDEATH_H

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

    /* 0030 */ SHADER_SELECTION m_useRect;
    /* 0034 */ CGxShader* m_shaders[SHADER_SELECTION::VARIANT_CAPACITY];

    virtual ~PassDeath();
    virtual bool Valid();
    virtual void Execute();

    PassDeath(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
};

#endif
