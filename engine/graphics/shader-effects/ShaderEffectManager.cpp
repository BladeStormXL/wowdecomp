#include <cstddef>
#include <cstdint>
#include <cstdio>
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"

TSHashTable<CShaderEffect, HASHKEY_STRI> CShaderEffectManager::m_ShaderList;

void CShaderEffectManager::DestroyAllEffects() {
    CShaderEffect* effect = CShaderEffectManager::m_ShaderList.m_fulllist.Head();

    while (effect) {
        effect = CShaderEffectManager::m_ShaderList.DeleteNode(effect);
    }
}

CShaderEffect* CShaderEffectManager::GetEffect(const char* name) {
    return CShaderEffectManager::m_ShaderList.Ptr(name);
}

CShaderEffect* CShaderEffectManager::CreateEffect(const char* name) {
    CShaderEffect* pEffect = CShaderEffectManager::m_ShaderList.Ptr(name);
    STORM_ASSERT(!pEffect);

    return CShaderEffectManager::m_ShaderList.New(name, 0, 0);
}

void CShaderEffectManager::ParseEffectCallback(const CShaderEffectParser::ParsedEffect& effect, void* param) {
    CShaderEffect* shaderEffect = CShaderEffectManager::m_ShaderList.New(effect.name, 0, 0);
    STORM_ASSERT(effect.fixedFuncPassCount <= 1);
    STORM_ASSERT(effect.shaderPassCount == 1);

    shaderEffect->InitEffect(effect.shaderPasses[0].m_vertexShader, effect.shaderPasses[0].m_pixelShader);

    for (uint32_t i = 0; i < effect.fixedFuncPassCount; i++) {
        const CShaderEffectParser::ParsedEffect::FixedFuncPass& pass = effect.fixedFuncPasses[i];
        shaderEffect->InitFixedFuncPass(pass.m_colorOps, pass.m_alphaOps, pass.m_pass);
    }
}

void CShaderEffectManager::AddEffectFile(const char* fileName) {
    char path[256];
    sprintf(path, "Shaders\\Effects\\%s", fileName);

    SFileImpl* file;
    SFileOpenFile(path, &file);

    if (!file) {
        return;
    }

    uint32_t size = SFileGetFileSize(file, nullptr);
    char* data = static_cast<char*>(SMemAlloc(size + 1, __FILE__, __LINE__, 0));
    SFileReadFile(file, data, size, nullptr, nullptr, 0);
    SFileCloseFile(file);

    CShaderEffectParser::ParseEffectFile(data, size, CShaderEffectManager::ParseEffectCallback, nullptr);

    delete[] data;
}
