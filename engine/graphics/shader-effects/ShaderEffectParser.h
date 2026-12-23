#ifndef ENGINE_SOURCE_SHADEREFFECT_SHADEREFFECTPARSER_H
#define ENGINE_SOURCE_SHADEREFFECT_SHADEREFFECTPARSER_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/shader-effects/Types.h"

class CShaderEffectParser {
    public:
    struct ParsedEffect {
        struct FixedFuncPass {
            uint32_t m_pass;
            EGxTexOp m_colorOps[3];
            EGxTexOp m_alphaOps[3];
        };

        struct ShaderPass {
            char m_vertexShader[64];
            char m_pixelShader[64];
        };

        char name[64];
        uint32_t fixedFuncPassCount;
        FixedFuncPass fixedFuncPasses[1];
        uint32_t shaderPassCount;
        ShaderPass shaderPasses[1];
    };

    static const char* s_gxTexOpNames[GxTexOps_Last];
    static const EGxTexOp s_gxTexOpValues[GxTexOps_Last];

    static int32_t ExtractFuncKeyword(const char* text, const char* keyword, char (*args)[64], uint32_t& argCount, uint32_t& pos);
    static void ParseEffect(char* data, uint32_t size, uint32_t& pos, char (*args)[64], uint32_t argCount, ParsedEffect* effect);
    static void ParseEffectFile(char* data, uint32_t size, void (*callback)(const ParsedEffect&, void*), void* param);
    static void ParseFixedFunc(char* data, uint32_t size, uint32_t& pos, char (*args)[64], uint32_t argCount, ParsedEffect* effect);
    static void ParseShader(char* data, uint32_t size, uint32_t& pos, char (*args)[64], uint32_t argCount, ParsedEffect* effect);
};

#endif
