#ifndef WOW_SOURCE_GAME_GAMECLIENT_PASSFOGCOMBINE_H
#define WOW_SOURCE_GAME_GAMECLIENT_PASSFOGCOMBINE_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/post-effects/FFX.h"

class CGxShader;
struct CGxBuf;
struct CGxPool;

class PassFogCombine : public FFX::Pass {
    public:
    uint32_t m_useRect;
    CGxShader* m_pixelShaders[2];
    CGxPool* m_vertexPool;
    CGxBuf* m_vertexBuf;
    CGxPool* m_indexPool;
    CGxBuf* m_indexBuf;
    uint32_t m_lastWidth;
    uint32_t m_lastHeight;
    float m_density;
    float m_fadeTime;

    ~PassFogCombine() override;
    bool Valid() override;
    void Execute() override;

    PassFogCombine(FFX::Tex** inputs, uint32_t count, FFX::Tex* output, EGxBlend blend);
    void BuildIndices();
    void BuildVertices(const C2iVector& size, FFX::Tex* tex0, FFX::Tex* tex1);
};

#endif
