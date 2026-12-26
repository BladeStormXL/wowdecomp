#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/models/data/ModelData.h"
#include "engine/models/Types.h"
#include "engine/math/C44Matrix.h"

class C3Vector;
class CM2Cache;
class CM2Lighting;
struct M2DepthFog;
class CM2Model;
class CM2Scene;
class CM2Shared;
class CParticleEmitter2;
class CShaderEffect;
struct M2Element;
struct CGxBuf;

class CM2SceneRender {
    public:
    // Fog color selection; separate from the distance/density equations.
    enum FOG_MODE : uint32_t {
        FOG_DISABLED = 0,
        FOG_LIGHTING_COLOR = 1,
        FOG_BLACK = 2,
        FOG_WHITE = 3,
        FOG_GRAY = 4,
        FOG_UNSET = 0xFFFFFFFF, // Initial value of both mode slots.
    };

    C44Matrix m_matrix;
    CM2Scene* m_scene;
    CM2Cache* m_cache;
    const ModelData* m_data;
    M2PASS m_pass;
    M2Element* m_curElement;
    M2Element* m_prevElement;
    M2_ELEMENT_TYPE m_curType;
    M2_ELEMENT_TYPE m_prevType;
    CM2Model* m_curModel;
    CM2Model* m_prevModel;
    CM2Shared* m_curShared;
    CM2Shared* m_prevShared;
    CM2Lighting* m_curLighting;
    CM2Lighting* m_prevLighting;
    int32_t m_curLocalLighting;
    int32_t m_prevLocalLighting;
    FOG_MODE m_curFogMode;
    FOG_MODE m_prevFogMode;
    const ModelBatch* m_curBatch;
    const ModelBatch* m_prevBatch;
    const ModelSection* m_skinSection;
    const ModelFileMaterial* m_curMaterial;
    const ModelFileMaterial* m_prevMaterial;
    CShaderEffect* m_hParticleEffect;
    CShaderEffect* m_hParticleUnlitEffect;
    CShaderEffect* m_hProjOpaqueEffect;
    CShaderEffect* m_hProjOpaqueUnlitEffect;
    CShaderEffect* m_hProjAddEffect;
    CShaderEffect* m_hProjAddUnlitEffect;
    ModelFileMaterial m_defaultMaterial;
    bool m_buffersSet; // Those of the model of the last batch could be.
    uint32_t m_particlePass; // The pass of CM2ParticleBatches being drawn.

    static void EndFixed();
    static uint32_t GetParticleBatch(uint32_t index, M2Element* elements, const uint32_t* indices, uint32_t count, uint32_t& numVertices);
    static int32_t LightingColorsMatch(const CM2Lighting* a, const CM2Lighting* b);

    CM2SceneRender(CM2Scene* scene);
    void BeginFixed(const C3Vector& position);
    void Draw(M2PASS pass, M2Element* elements, uint32_t* indices, uint32_t count);
    void DrawBatch();
    uint32_t DrawBatchedParticle(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count);
    void DrawBatchDoodad(M2Element* elements, uint32_t* indices);
    void DrawBatchProj();
    void DrawCallback();
    uint32_t DrawParticle(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count);
    void DrawRibbon();
    void RenderBatchedParticle(CParticleEmitter2* emitter, CGxBuf* buf, EGxVertexBufferFormat format, uint32_t vertexCount, uint32_t indexCount);
    void SetupBillboardView(const C3Vector& position);
    /// @param placeFog  takes the place of the fog of the light setting; null for that one
    void SetupLighting(const M2DepthFog* placeFog = nullptr);
    /// SetupLighting for an emitter: with the fogs of the world at its place, where the scene has them.
    void SetupLightingOf(const CParticleEmitter2& emitter);
    void SetupMaterial();
    void SetupTextures();
};
