#pragma once

#include <cstdint>
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/models/M2Model.h"

struct CVar;
class CMapObjGroup;
class C44Matrix;
class CMapObjDef;
class CiRect;

extern CVar* g_shadowCull;
extern CVar* g_shadowScissor;
extern CVar* g_shadowInstancing;
extern CVar* g_shadowStaticMaps;
extern CVar* g_shadowFitView;
extern CVar* g_shadowMaps;
extern CVar* g_shadowTextureSize;
extern CVar* g_shadowSoft;

struct ShadowQueryBuffers {
    uint32_t m_groupCount;
    CMapObjGroup** m_groups;
    C44Matrix** m_groupMatrices; // Parallel owner world-matrix pointers, one per group.
    CModelBatchList m_untextured;
    CModelBatchList m_textured;
};

class CShadowQuery {
    public:
    static ShadowQueryBuffers s_bandBuffers[3];
    static float s_cutoffHeight;

    static void Update();

    static void FreeBuffers();
    static void AllocBuffers();
    static void GatherShadowCasters(CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand);
    static void QueryMapObjDefs(CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand);
    /// The part of QueryMapObjDefs for one of them.
    static void QueryMapObjDef(CMapObjDef* def, CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand);
    static void QueryTerrain(CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand);
    static void QueryMapObjDefsBand(CShadowCacheQueryData& data, int32_t band);
    static void QueryTerrainBand(CShadowCacheQueryData& data, int32_t band);
    static uint8_t s_stamp;
    /// The depth bias by slope of the draws into a map, in texels: set before RenderCasters and RenderCallback.
    static float s_slopeBias;
    static void Clear(CGxTex* target, CGxTex* depthTarget, float* rect);
    /// The chunks a box is over.
    static void GetChunkRect(const CAaBox& box, CiRect& rect);
    static void GetSize(CShadowCacheQueryData& data, int32_t band, float* minSize, float* maxSize);
    static void FrustumCallback(CFrustum& frustum, C44Matrix& matrix, const C3Vector& direction, CShadowCacheQueryData& data, int32_t band);
    static void Initialize();
    static void MatrixCallback(C3Vector& center, float radius, C44Matrix& matrix, C3Vector& direction, int32_t band);
    static int32_t QueryCallback(CShadowCacheQueryData& data, uint32_t frame);
    /**
     * Draws the casters gathered for a band.
     *
     * @param clear  false to draw them over what the map holds
     */
    static void RenderCasters(CShadowCacheQueryData& data, int32_t band, CGxTex* target, CGxTex* colorTarget, C3Vector& direction, bool clear);
    static int32_t RenderCallback(CShadowCacheQueryData& data, int32_t band, CGxTex* target, CGxTex* colorTarget, C3Vector& direction);
};
