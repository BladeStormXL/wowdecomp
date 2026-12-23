#ifndef ENGINE_SOURCE_SHADEREFFECT_SHADEREFFECTMANAGER_H
#define ENGINE_SOURCE_SHADEREFFECT_SHADEREFFECTMANAGER_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectParser.h"
#include "engine/storm/stpl.h"

class CShaderEffectManager {
    public:
    static TSHashTable<CShaderEffect, HASHKEY_STRI> m_ShaderList;

    static void AddEffectFile(const char* fileName);
    static CShaderEffect* CreateEffect(const char* name);
    static void DestroyAllEffects();
    static CShaderEffect* GetEffect(const char* name);
    static void ParseEffectCallback(const CShaderEffectParser::ParsedEffect& effect, void* param);
};

#endif
