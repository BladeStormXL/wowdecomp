#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/base/Handle.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"

float CShadowCache::s_debugAspect = 1.0f;

int32_t CShadowCache::s_recreateTextures = 1;

const float CShadowCache::s_bandRadius[3] = { 40.0f, 160.0f, 640.0f };

const float CShadowCache::s_bandUpdateDistance[3] = { 4.0f, 16.0f, 1024.0f };

const char* CShadowCache::s_shadowModeDescs[NUM_SHADOW_MODES + 1] = {
    "[LOWEST]Precomputed terrain and no dynamic shadows.",
    "[LOW]Precomputed terrain and dynamic PC/NPC shadows (low-res).",
    "[MEDIUM]Precomputed terrain and dynamic PC/NPC shadows (high-res).",
    "[MED-HIGH]Full environmental and PC/NPC shadows, low-res, lg-dist.",
    "[HIGH]Full environmental and PC/NPC shadows, hi-res, lg-dist.",
    "[VERY HIGH]Cascaded shadow maps.",
    "[INVALID]Unsupported quality level.",
};

const uint32_t CShadowCache::s_shadowValues[NUM_SHADOW_MODES + 1] = { 0, 1, 1, 2, 2, 3, 3 };

HTEXTURE CShadowCache::s_intDynShadow;

BOOL CShadowCache::s_needsRebuild;

uint32_t CShadowCache::s_shadowSize;

EShadowMode CShadowCache::s_shadowMode;

ShadowMatrixCallback CShadowCache::s_matrixCallback;

ShadowFrustumCallback CShadowCache::s_frustumCallback;

ShadowQueryCallback CShadowCache::s_queryCallback;

ShadowRenderCallback CShadowCache::s_renderCallback;

int32_t CShadowCache::s_debugLevel;

uint8_t CShadowCache::s_frameCounter;

CRect CShadowCache::s_extDynShadowCullRect;

C3Vector CShadowCache::s_sunDir;

C4Vector CShadowCache::s_sunDirViewSpace;

C4Vector CShadowCache::s_cutoffPlane;

C4Vector CShadowCache::s_cutoffPlaneDefault;

float CShadowCache::s_textureSize[2];

float CShadowCache::s_shadowScale;

C4Vector CShadowCache::s_pcfOffsets[8];

CShadowBand CShadowCache::s_extDynShadow;

CShadowBand CShadowCache::s_extShadowBands[3];

C4Vector CShadowCache::s_shadowMatrices[12];

CShadowBand CShadowCache::s_intSquare;

C4Vector CShadowCache::s_intShadowMatrix[3];

HTEXTURE CShadowCache::s_staticShadows[CShadowCache::NUM_MAPS + CShadowCache::NUM_FAR_MAPS];

uint32_t CShadowCache::s_staticMargin;

BOOL CShadowCache::s_useStaticShadows = 1;

uint32_t CShadowCache::s_wholeEachFrame;

ShadowUpdateCallback CShadowCache::s_updateCallback;

uint32_t CShadowCache::s_generation;

ShadowFit CShadowCache::s_fit;

uint32_t CShadowCache::s_mapCount = CShadowCache::NUM_MAPS;

float CShadowCache::s_splits[CShadowCache::NUM_MAPS];

float CShadowCache::s_depthOffsets[CShadowCache::NUM_MAPS];

/// The depths a map holds, from the near plane of the light at 1 to its far plane.
static const float MAP_DEPTHS = 3999.0f;
/// How far the game's own programs read around a place for a soft edge. They have one number for all the maps. The texels of the two
/// near maps grow with ShadowFit::softEdge, and this many of them give about that width: less in the first, more in the second.
static const float SOFT_RING_TEXELS = 2.0f;
/// Maps larger than this are made only when the card has room for this many images of their size.
static const uint32_t LARGE_MAP_SIZE = 2048;
static const uint64_t LARGE_MAP_IMAGES = 10;
/// The card did not take a target while the maps were larger than LARGE_MAP_SIZE: they stay at that size until the client ends.
static bool s_largeMapsRefused = false;
/// The size of the maps that were just given back, whose memory still counts as used while the new ones are made; 0 for none.
static uint32_t s_replacedSize = 0;
/// GxVideoMemory::targetsOffCard when the maps were made.
static uint32_t s_targetsOffCard = 0;

static void ShadowCacheTextureCallback(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
}

uint32_t CShadowCache::GetMaxShadowMode() {
    return NUM_SHADOW_MODES - 1;
}

const char* CShadowCache::GetShadowModeDesc(uint32_t mode) {
    if (mode >= NUM_SHADOW_MODES + 1) {
        return CShadowCache::s_shadowModeDescs[NUM_SHADOW_MODES];
    }

    return CShadowCache::s_shadowModeDescs[mode];
}

EShadowMode CShadowCache::GetShadowMode() {
    return CShadowCache::s_recreateTextures == 0 ? CShadowCache::s_shadowMode : SHADOW_LOWEST;
}

void CShadowCache::SetMatrixCallback(ShadowMatrixCallback callback) {
    CShadowCache::s_matrixCallback = callback;
}

void CShadowCache::SetFrustumCallback(ShadowFrustumCallback callback) {
    CShadowCache::s_frustumCallback = callback;
}

void CShadowCache::SetQueryCallback(ShadowQueryCallback callback) {
    CShadowCache::s_queryCallback = callback;
}

void CShadowCache::SetUpdateCallback(ShadowUpdateCallback callback) {
    CShadowCache::s_updateCallback = callback;
}

void CShadowCache::SetUseStaticShadows(BOOL use, uint32_t wholeEachFrame) {
    if (CShadowCache::s_useStaticShadows != use || CShadowCache::s_wholeEachFrame != wholeEachFrame) {
        CShadowCache::s_useStaticShadows = use;
        CShadowCache::s_wholeEachFrame = wholeEachFrame;
        CShadowCache::s_recreateTextures = 1;
    }
}

void CShadowCache::SetFit(const ShadowFit& fit) {
    if (CShadowCache::s_fit != fit) {
        const bool remade = CShadowCache::s_fit.on != fit.on || CShadowCache::s_fit.size != fit.size || CShadowCache::s_fit.maps != fit.maps;
        CShadowCache::s_fit = fit;

        if (remade) {
            CShadowCache::s_recreateTextures = 1;
        } else {
            // What was kept is as wide, or as soft, as was asked before.
            CShadowCache::s_generation++;
        }
    }
}

bool CShadowCache::IsFitted() {
    return CShadowCache::s_fit.on && CShadowCache::s_fit.maps && CShadowCache::s_shadowMode >= SHADOW_MEDIUM_HIGH && CShaderEffect::s_usePcfFiltering
        && CShadowCache::s_updateCallback;
}

HTEXTURE CShadowCache::GetOutsideMap(uint32_t map) {
    map = std::min(map, CShadowCache::s_mapCount - 1);

    if (!map) {
        return CShadowCache::s_extDynShadow.m_textures[CShaderEffect::s_usePcfFiltering];
    }

    const CShadowBand& band = CShadowCache::s_extShadowBands[map - 1];
    return band.m_textures[band.m_current];
}

uint32_t CShadowCache::FirstFarMap() {
    const uint32_t count = CShadowCache::s_mapCount;
    const uint32_t first = count > CShadowCache::NUM_FAR_MAPS ? count - CShadowCache::NUM_FAR_MAPS : std::min(count, 1u);
    // A map drawn whole each frame is no far map: nothing of it is made in steps.
    return CShadowCache::IsFitted() ? std::min(std::max(first, CShadowCache::s_wholeEachFrame), count) : first;
}

bool CShadowCache::UsesUpdateCallback() {
    return CShadowCache::s_staticShadows[0] || CShadowCache::IsFitted();
}

void CShadowCache::SetRenderCallback(ShadowRenderCallback callback) {
    CShadowCache::s_renderCallback = callback;
}

void __fastcall CShadowCache::NotifyTexturesRecreate() {
    CShadowCache::s_recreateTextures = 1;
}

uint32_t CShadowCache::GetShadowValue() {
    const EShadowMode mode = CShadowCache::GetShadowMode();

    // Fitted maps are drawn each frame and hold what moves too, whatever the mode.
    if (mode >= SHADOW_MEDIUM_HIGH && CShadowCache::IsFitted()) {
        return CShadowCache::s_shadowValues[SHADOW_VERY_HIGH];
    }

    return CShadowCache::s_shadowValues[mode];
}

void CShadowCache::SetDebugParams(float aspect, int32_t level) {
    CShadowCache::s_debugAspect = aspect;
    CShadowCache::s_debugLevel = level;
}

void CShadowCache::SetShadowScale(float scale) {
    CShadowCache::s_shadowScale = scale;
}

CShadowBand::CShadowBand() {
    this->m_textures[0] = nullptr;
    this->m_textures[1] = nullptr;
    this->m_radius = 0.0f;
    this->m_updateDistance = 0.0f;
    this->m_lastPos = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_pos = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_dir = C3Vector(1.0f, 0.0f, 0.0f);
    this->m_updateCount = 0;
    this->m_current = 0;
    this->m_returns = 0;
    this->m_sunDir = C3Vector(0.0f, 0.0f, 0.0f);
}

int32_t CShadowCache::ValidateShadowMode(EShadowMode mode) {
    int32_t vertexTarget = g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Vertex];
    int32_t pixelTarget = g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel];
    int32_t depthFormat = g_theGxDevicePtr->Caps().m_rttFormat[GxTex_D24X8] || g_theGxDevicePtr->Caps().m_rttFormat[GxTex_R32F];

    switch (mode) {
        case SHADOW_LOWEST:
            return 1;

        case SHADOW_LOW:
        case SHADOW_MEDIUM:
            if (vertexTarget != GxShVS_vs_1_1 && vertexTarget != GxShVS_vs_2_0 && vertexTarget != GxShVS_vs_3_0) {
                return 0;
            }

            if (pixelTarget != GxShPS_ps_2_0 && pixelTarget != GxShPS_ps_3_0) {
                return 0;
            }

            return depthFormat;

        case SHADOW_MEDIUM_HIGH:
        case SHADOW_HIGH:
        case SHADOW_VERY_HIGH:
            if (vertexTarget != GxShVS_vs_3_0 || pixelTarget != GxShPS_ps_3_0) {
                return 0;
            }

            return depthFormat;

        default:
            return 0;
    }
}

int32_t CShadowCache::SetShadowMode(EShadowMode mode) {
    if (!CShadowCache::ValidateShadowMode(mode)) {
        return 0;
    }

    CShadowCache::s_shadowMode = mode;
    CShadowCache::s_recreateTextures = 1;

    return 1;
}

void CShadowCache::Destroy() {
    if (CShadowCache::s_extDynShadow.m_textures[0]) {
        HandleClose(reinterpret_cast<HOBJECT>(CShadowCache::s_extDynShadow.m_textures[0]));
        CShadowCache::s_extDynShadow.m_textures[0] = nullptr;
    }

    if (CShadowCache::s_extDynShadow.m_textures[1]) {
        HandleClose(reinterpret_cast<HOBJECT>(CShadowCache::s_extDynShadow.m_textures[1]));
        CShadowCache::s_extDynShadow.m_textures[1] = nullptr;
    }

    if (CShadowCache::s_intDynShadow) {
        HandleClose(reinterpret_cast<HOBJECT>(CShadowCache::s_intDynShadow));
        CShadowCache::s_intDynShadow = nullptr;
    }

    for (uint32_t i = 0; i < 3; i++) {
        CShadowBand& band = CShadowCache::s_extShadowBands[i];

        if (band.m_textures[0]) {
            HandleClose(reinterpret_cast<HOBJECT>(band.m_textures[0]));
            band.m_textures[0] = nullptr;
        }

        if (band.m_textures[1]) {
            HandleClose(reinterpret_cast<HOBJECT>(band.m_textures[1]));
            band.m_textures[1] = nullptr;
        }
    }

    for (HTEXTURE& texture : CShadowCache::s_staticShadows) {
        if (texture) {
            HandleClose(reinterpret_cast<HOBJECT>(texture));
            texture = nullptr;
        }
    }

    g_theGxDevicePtr->RemoveTextureRecreationCallback(CShadowCache::NotifyTexturesRecreate);
}

void CShadowCache::InitPcfOffsets() {
    float size = CShadowCache::s_shadowSize;
    CShadowCache::s_textureSize[0] = size;
    CShadowCache::s_textureSize[1] = size;

    float texel = 1.0 / size;

    CShadowCache::s_pcfOffsets[0].x = 0.8f * texel;
    CShadowCache::s_pcfOffsets[0].y = -1.0f * texel;
    CShadowCache::s_pcfOffsets[0].z = 0.0f;
    CShadowCache::s_pcfOffsets[0].w = 0.0f;
    CShadowCache::s_pcfOffsets[1].x = texel * -0.2f;
    CShadowCache::s_pcfOffsets[1].y = texel * -0.8f;
    CShadowCache::s_pcfOffsets[1].z = 0.0f;
    CShadowCache::s_pcfOffsets[1].w = 0.0f;
    CShadowCache::s_pcfOffsets[2].x = texel * 0.2f;
    CShadowCache::s_pcfOffsets[2].y = texel * -0.6f;
    CShadowCache::s_pcfOffsets[2].z = 0.0f;
    CShadowCache::s_pcfOffsets[2].w = 0.0f;
    CShadowCache::s_pcfOffsets[3].x = texel;
    CShadowCache::s_pcfOffsets[3].y = -0.4f * texel;
    CShadowCache::s_pcfOffsets[3].z = 0.0f;
    CShadowCache::s_pcfOffsets[3].w = 0.0f;
    CShadowCache::s_pcfOffsets[4].x = texel * -0.6f;
    CShadowCache::s_pcfOffsets[4].y = texel * -0.2f;
    CShadowCache::s_pcfOffsets[4].z = 0.0f;
    CShadowCache::s_pcfOffsets[4].w = 0.0f;
    CShadowCache::s_pcfOffsets[5].x = texel * 0.6f;
    CShadowCache::s_pcfOffsets[5].y = texel * 0.2f;
    CShadowCache::s_pcfOffsets[5].z = 0.0f;
    CShadowCache::s_pcfOffsets[5].w = 0.0f;
    CShadowCache::s_pcfOffsets[6].x = -1.0f * texel;
    CShadowCache::s_pcfOffsets[6].y = -0.4f * texel;
    CShadowCache::s_pcfOffsets[6].z = 0.0f;
    CShadowCache::s_pcfOffsets[6].w = 0.0f;
    CShadowCache::s_pcfOffsets[7].x = -0.4f * texel;
    CShadowCache::s_pcfOffsets[7].y = texel * -0.6f;
    CShadowCache::s_pcfOffsets[7].z = 0.0f;
    CShadowCache::s_pcfOffsets[7].w = 0.0f;
}

/**
 * The points the game's own programs read around a place, eight of them of which some take every second one. The game's are a
 * texel around it, to one side. For a soft edge of fitted maps they are a ring, twice as far.
 */
static const float* PcfOffsets() {
    static C4Vector s_ring[8];

    if (!CShadowCache::IsFitted() || !CShadowCache::s_fit.soft) {
        return &CShadowCache::s_pcfOffsets[0].x;
    }

    const float texel = 1.0f / static_cast<float>(CShadowCache::s_shadowSize);

    for (uint32_t i = 0; i < std::size(s_ring); i++) {
        // Every second one is far out, a quarter of a turn after the one before. Those between them are half as far.
        const float angle = 0.46f + static_cast<float>(i) * 0.7853982f;
        const float reach = (i % 2 ? 0.5f : 1.0f) * SOFT_RING_TEXELS * texel;
        s_ring[i].x = cosf(angle) * reach;
        s_ring[i].y = sinf(angle) * reach;
        s_ring[i].z = 0.0f;
        s_ring[i].w = 0.0f;
    }

    return &s_ring[0].x;
}

void CShadowCache::SetShadowMapGenericGlobal() {
    if (CShadowCache::s_recreateTextures) {
        return;
    }

    EShadowMode mode = CShadowCache::s_shadowMode;

    if (mode <= SHADOW_LOWEST) {
        return;
    }

    GxShaderConstantsSet(GxSh_Vertex, 224, &CShadowCache::s_shadowMatrices[0].x, 12);
    GxShaderConstantsSet(GxSh_Pixel, 4, &CShadowCache::s_sunDirViewSpace.x, 1);
    GxShaderConstantsSet(GxSh_Pixel, 5, PcfOffsets(), 8);

    if (mode > SHADOW_MEDIUM) {
        g_theGxDevicePtr->RsSet(GxRs_Texture5, TextureGetGxTex(CShadowCache::GetOutsideMap(1), 1, nullptr));
        g_theGxDevicePtr->RsSet(GxRs_Texture6, TextureGetGxTex(CShadowCache::GetOutsideMap(2), 1, nullptr));
        g_theGxDevicePtr->RsSet(GxRs_Texture7, TextureGetGxTex(CShadowCache::GetOutsideMap(3), 1, nullptr));
    }
}

void CShadowCache::SetShadowMapGenericInterior(int32_t interior) {
    if (CShadowCache::s_recreateTextures) {
        return;
    }

    EShadowMode mode = CShadowCache::s_shadowMode;

    if (mode <= SHADOW_LOWEST) {
        return;
    }

    const C4Vector* cutoffPlane = &CShadowCache::s_cutoffPlane;
    CGxTex* texture = TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr);

    if (!interior) {
        texture = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[CShaderEffect::s_usePcfFiltering], 1, nullptr);

        if (mode > SHADOW_MEDIUM) {
            cutoffPlane = &CShadowCache::s_cutoffPlaneDefault;
        }
    }

    if (CShadowCache::IsFitted()) {
        // In the place of the first rows of SetShadowMapGenericGlobal.
        GxShaderConstantsSet(GxSh_Vertex, 224, interior ? &CShadowCache::s_intShadowMatrix[0].x : &CShadowCache::s_shadowMatrices[0].x, 3);
    }

    GxShaderConstantsSet(GxSh_Pixel, 3, &cutoffPlane->x, 1);
    g_theGxDevicePtr->RsSet(GxRs_Texture4, texture);
}

void CShadowCache::SetShadowMapTerrain() {
    if (CShadowCache::s_recreateTextures) {
        return;
    }

    EShadowMode mode = CShadowCache::s_shadowMode;

    if (mode <= SHADOW_LOWEST) {
        return;
    }

    GxShaderConstantsSet(GxSh_Vertex, 37, &CShadowCache::s_shadowMatrices[0].x, 12);
    GxShaderConstantsSet(GxSh_Pixel, 3, PcfOffsets(), 8);
    g_theGxDevicePtr->RsSet(GxRs_Texture5, TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[CShaderEffect::s_usePcfFiltering], 1, nullptr));

    if (mode > SHADOW_MEDIUM) {
        g_theGxDevicePtr->RsSet(GxRs_Texture6, TextureGetGxTex(CShadowCache::GetOutsideMap(1), 1, nullptr));
        g_theGxDevicePtr->RsSet(GxRs_Texture7, TextureGetGxTex(CShadowCache::GetOutsideMap(2), 1, nullptr));
        g_theGxDevicePtr->RsSet(GxRs_Texture8, TextureGetGxTex(CShadowCache::GetOutsideMap(3), 1, nullptr));
    }
}

void CShadowCache::SetShadowMapDetailDoodad() {
    if (CShadowCache::s_recreateTextures) {
        return;
    }

    EShadowMode mode = CShadowCache::s_shadowMode;

    if (mode <= SHADOW_LOWEST) {
        return;
    }

    GxShaderConstantsSet(GxSh_Vertex, 23, &CShadowCache::s_shadowMatrices[0].x, 12);
    GxShaderConstantsSet(GxSh_Pixel, 3, &CShadowCache::s_cutoffPlaneDefault.x, 1);
    GxShaderConstantsSet(GxSh_Pixel, 4, &CShadowCache::s_sunDirViewSpace.x, 1);
    GxShaderConstantsSet(GxSh_Pixel, 5, PcfOffsets(), 8);
    g_theGxDevicePtr->RsSet(GxRs_Texture4, TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[CShaderEffect::s_usePcfFiltering], 1, nullptr));

    if (mode > SHADOW_MEDIUM) {
        g_theGxDevicePtr->RsSet(GxRs_Texture5, TextureGetGxTex(CShadowCache::GetOutsideMap(1), 1, nullptr));
        g_theGxDevicePtr->RsSet(GxRs_Texture6, TextureGetGxTex(CShadowCache::GetOutsideMap(2), 1, nullptr));
        g_theGxDevicePtr->RsSet(GxRs_Texture7, TextureGetGxTex(CShadowCache::GetOutsideMap(3), 1, nullptr));
    }
}

void CShadowCache::GatherBands(CShadowCacheQueryData& data, const C3Vector& pos, CFrustum& frustum, BOOL useCullFrustum) {
    uint32_t frame = 0;

    if (CShadowCache::GetShadowMode() < SHADOW_VERY_HIGH) {
        const uint32_t returns = TextureLevelsReturns();
        C44Matrix identity;

        for (uint32_t i = 0; i < 3; i++) {
            CShadowBand& band = CShadowCache::s_extShadowBands[i];

            data.m_textureIndex[i] = band.m_current == 0;
            data.m_active[i] = 0;

            if (!band.m_updateCount) {
                float dx = band.m_lastPos.x - pos.x;
                float dy = band.m_lastPos.y - pos.y;
                float dz = band.m_lastPos.z - pos.z;

                if (dx * dx + dy * dy + dz * dz <= band.m_updateDistance && band.m_returns == returns) {
                    continue;
                }
            }

            data.m_radius[i] = band.m_radius;

            if (!band.m_updateCount) {
                band.m_pos = pos;
                band.m_returns = returns;
            }

            data.m_pos[i] = band.m_pos;

            float step;
            uint32_t row;

            if (i >= 2) {
                step = data.m_radius[i] * 0.4f;
                data.m_bounds[i][0] = (band.m_updateCount % 5) * step - data.m_radius[i];
                data.m_bounds[i][1] = data.m_bounds[i][0] + step;
                row = band.m_updateCount / 5;
            } else {
                step = data.m_radius[i] * 0.6666667f;
                data.m_bounds[i][0] = (band.m_updateCount % 3) * step - data.m_radius[i];
                data.m_bounds[i][1] = data.m_bounds[i][0] + step;
                row = band.m_updateCount / 3;
            }

            data.m_bounds[i][2] = row * step - data.m_radius[i];
            data.m_bounds[i][3] = step + data.m_bounds[i][2];

            data.m_bounds[i][1] = data.m_radius[i] * 2.0f * (ceil(CShadowCache::s_shadowSize / (data.m_radius[i] + data.m_radius[i]) * data.m_bounds[i][1]) / CShadowCache::s_shadowSize);
            data.m_bounds[i][3] = ceil(CShadowCache::s_shadowSize / (2.0f * data.m_radius[i]) * data.m_bounds[i][3]) / CShadowCache::s_shadowSize * (data.m_radius[i] + data.m_radius[i]);

            float scale = 0.5f / data.m_radius[i];
            data.m_texBounds[i][0] = data.m_bounds[i][0] * scale + 0.5f;
            data.m_texBounds[i][1] = data.m_bounds[i][1] * scale + 0.5f;
            data.m_texBounds[i][2] = 0.5f - data.m_bounds[i][3] * scale;
            data.m_texBounds[i][3] = 0.5f - scale * data.m_bounds[i][2];

            CShadowCache::s_frustumCallback(data.m_frustums[i], data.m_matrices[i], band.m_dir, data, i);
            data.m_frustums[i].Extents(data.m_extents[i]);

            if (i && data.m_active[i - 1]) {
                data.m_cullFrustums[i] = frustum;
                data.m_useCullFrustum[i] = 1;
            } else {
                data.m_useCullFrustum[i] = 0;
            }

            data.m_queryFlags[i] = CShadowCacheQueryData::QUERY_STATIC;

            float bounds[4];
            bounds[0] = data.m_bounds[i][0];
            bounds[1] = data.m_bounds[i][1];
            bounds[2] = data.m_bounds[i][2];
            bounds[3] = data.m_bounds[i][3];

            data.m_bounds[i][0] = -data.m_radius[i];
            data.m_bounds[i][1] = data.m_radius[i];
            data.m_bounds[i][2] = -data.m_radius[i];
            data.m_bounds[i][3] = data.m_radius[i];

            CShadowCache::s_frustumCallback(frustum, identity, band.m_dir, data, i);
            frustum.InvertPlanes();

            data.m_bounds[i][0] = bounds[0];
            data.m_bounds[i][1] = bounds[1];
            data.m_bounds[i][2] = bounds[2];
            data.m_bounds[i][3] = bounds[3];

            band.m_updateCount++;

            if ((i < 2 && band.m_updateCount >= 9) || (i == 2 && band.m_updateCount >= 25)) {
                band.m_lastPos = band.m_pos;
                band.m_updateCount = 0;
                band.m_current = band.m_current == 0;
            }

            data.m_active[i] = 1;
            data.m_lastBand = i;
        }
    } else {
        frame = CShadowCache::s_frameCounter;

        for (uint32_t i = 0; i < 3; i++) {
            CShadowBand& band = CShadowCache::s_extShadowBands[i];

            data.m_textureIndex[i] = 0;
            data.m_active[i] = 0;
            data.m_radius[i] = band.m_radius;
            band.m_pos = pos;

            float cell;

            if (i == 0) {
                cell = 2.0f;
            } else if (i == 1) {
                cell = 4.0f;
            } else {
                cell = 16.0f;
            }

            float invCell = 1.0f / cell;
            band.m_pos.x = floor(invCell * band.m_pos.x) * cell;
            band.m_pos.y = floor(band.m_pos.y * invCell) * cell;
            band.m_pos.z = floor(band.m_pos.z * invCell) * cell;

            data.m_pos[i] = band.m_pos;

            data.m_bounds[i][0] = -data.m_radius[i];
            data.m_bounds[i][1] = data.m_radius[i];
            data.m_bounds[i][2] = -data.m_radius[i];
            data.m_bounds[i][3] = data.m_radius[i];

            data.m_texBounds[i][0] = 0.0f;
            data.m_texBounds[i][1] = 1.0f;
            data.m_texBounds[i][2] = 0.0f;
            data.m_texBounds[i][3] = 1.0f;

            CShadowCache::s_frustumCallback(data.m_frustums[i], data.m_matrices[i], band.m_dir, data, i);
            data.m_frustums[i].Extents(data.m_extents[i]);

            data.m_useCullFrustum[i] = useCullFrustum;

            if (useCullFrustum) {
                data.m_cullFrustums[i] = frustum;
            }

            data.m_queryFlags[i] = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_BILLBOARDED | CShadowCacheQueryData::QUERY_STATIC;
            frustum = data.m_frustums[i];
            frustum.InvertPlanes();

            band.m_lastPos = band.m_pos;
            data.m_active[i] = 1;
            data.m_lastBand = i;
            useCullFrustum = 1;
        }
    }

    CShadowCache::s_queryCallback(data, frame);
}

void CShadowCache::RenderBands(CShadowCacheQueryData& data) {
    EShadowMode mode = CShadowCache::GetShadowMode();

    for (int32_t i = 0; i <= data.m_lastBand; i++) {
        if (!data.m_active[i]) {
            continue;
        }

        CShadowBand& band = CShadowCache::s_extShadowBands[i];
        CGxTex* colorTarget = nullptr;
        CGxTex* target;

        if (CShaderEffect::s_usePcfFiltering) {
            if (mode < SHADOW_VERY_HIGH) {
                colorTarget = TextureGetGxTex(band.m_textures[data.m_textureIndex[i]], 1, nullptr);
            } else {
                colorTarget = TextureGetGxTex(band.m_textures[0], 1, nullptr);
            }

            target = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);
        } else if (mode >= SHADOW_VERY_HIGH) {
            target = TextureGetGxTex(band.m_textures[0], 1, nullptr);
        } else {
            target = TextureGetGxTex(band.m_textures[data.m_textureIndex[i]], 1, nullptr);
        }

        CShadowCache::s_renderCallback(data, i, target, colorTarget, band.m_dir);
    }
}

/// The three rows a place is read with, from the matrix of a map.
static void PutRows(const C44Matrix& matrix, C4Vector* rows) {
    rows[0].x = matrix.a0;
    rows[0].y = matrix.b0;
    rows[0].z = matrix.c0;
    rows[0].w = matrix.d0;
    rows[1].x = matrix.a1;
    rows[1].y = matrix.b1;
    rows[1].z = matrix.c1;
    rows[1].w = matrix.d1;
    rows[2].x = matrix.a2;
    rows[2].y = matrix.b2;
    rows[2].z = matrix.c2;
    rows[2].w = matrix.d2;
}

void CShadowCache::PostUpdate() {
    if (!CShadowCache::s_matrixCallback || !CShadowCache::s_frustumCallback || !CShadowCache::s_queryCallback || !CShadowCache::s_renderCallback) {
        return;
    }

    C44Matrix scale;
    C44Matrix translate;

    // A fitted map is read with the depths it holds, to the last digit: the offsets of its readers are small.
    scale.Scale(C3Vector(1.0f, -1.0f, CShadowCache::IsFitted() ? 1.0f / MAP_DEPTHS : CShadowCache::s_shadowScale));

    C3Vector offset;
    offset.x = 0.5f / CShadowCache::s_textureSize[0];
    offset.y = offset.x;
    offset.z = 0.0f;
    translate.Translate(offset);

    // The matrices are made with the light each map was drawn with.
    const C3Vector sunDir = CShadowCache::s_sunDir;
    C44Matrix matrix;
    CShadowCache::s_sunDir = CShadowCache::s_extDynShadow.m_sunDir;
    CShadowCache::s_matrixCallback(CShadowCache::s_extDynShadow.m_lastPos, CShadowCache::s_extDynShadow.m_radius, matrix, CShadowCache::s_extDynShadow.m_dir, -1);
    matrix = matrix * scale * translate;
    PutRows(matrix, &CShadowCache::s_shadowMatrices[0]);

    for (int32_t i = 0; i < 3; i++) {
        CShadowBand& band = CShadowCache::s_extShadowBands[i];

        CShadowCache::s_sunDir = band.m_sunDir;
        CShadowCache::s_matrixCallback(band.m_lastPos, band.m_radius, matrix, band.m_dir, i);
        matrix = matrix * scale * translate;
        PutRows(matrix, &CShadowCache::s_shadowMatrices[3 + 3 * i]);
    }

    if (CShadowCache::IsFitted()) {
        // As the squares around the player are read.
        CShadowBand& inside = CShadowCache::s_intSquare;
        scale = C44Matrix();
        scale.Scale(C3Vector(1.0f, -1.0f, CShadowCache::s_shadowScale));
        CShadowCache::s_sunDir = inside.m_sunDir;
        CShadowCache::s_matrixCallback(inside.m_lastPos, inside.m_radius, matrix, inside.m_dir, INTERIOR_BAND);
        matrix = matrix * scale * translate;
        PutRows(matrix, CShadowCache::s_intShadowMatrix);
    }

    CShadowCache::s_sunDir = sunDir;
}

CShadowCacheQueryData::CShadowCacheQueryData() {
    for (uint32_t i = 0; i < 3; i++) {
        this->m_cullRects[i].minY = 0.0f;
        this->m_cullRects[i].minX = 0.0f;
        this->m_cullRects[i].maxY = 0.0f;
        this->m_cullRects[i].maxX = 0.0f;
    }

    for (uint32_t i = 0; i < 3; i++) {
        this->m_queryFlags[i] = QUERY_NONE;
        this->m_active[i] = 0;
        this->m_useCullFrustum[i] = 0;
        this->m_textureIndex[i] = 0;
        this->m_radius[i] = 0.0f;
        this->m_bounds[i][0] = 0.0f;
        this->m_bounds[i][1] = 0.0f;
        this->m_bounds[i][2] = 0.0f;
        this->m_bounds[i][3] = 0.0f;
        this->m_texBounds[i][0] = 0.0f;
        this->m_texBounds[i][1] = 0.0f;
        this->m_texBounds[i][2] = 0.0f;
        this->m_texBounds[i][3] = 0.0f;
    }

    this->m_useFrustum = 0;
    this->m_lastBand = -1;
}

void CShadowCache::ClearBandTextures() {
    CShadowCache::s_generation++;

    if (CShadowCache::s_shadowMode <= SHADOW_MEDIUM) {
        CShadowCache::s_needsRebuild = 0;
        return;
    }

    CGxTex* colorTarget = nullptr;
    CGxTex* depthTarget = nullptr;
    g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, colorTarget);

    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
    GxXformViewport(minX, maxX, minY, maxY, minZ, maxZ);

    CImVector clearColor;
    clearColor.b = 0xFF;
    clearColor.g = 0xFF;
    clearColor.r = 0xFF;
    clearColor.a = 0xFF;

    if (CShaderEffect::s_usePcfFiltering) {
        GxRsSet(GxRs_ColorWrite, GxColorWrite_None);
        g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Depth, depthTarget);
    }

    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);

    if (CShaderEffect::s_usePcfFiltering) {
        if (CShadowCache::s_extDynShadow.m_textures[0]) {
            GxRenderTargetSet(GxBuffers_Color, TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr), 0);
        }

        if (CShadowCache::s_extDynShadow.m_textures[1]) {
            GxRenderTargetSet(GxBuffers_Depth, TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[1], 1, nullptr), 0);
            GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);
        }

        if (CShadowCache::s_intDynShadow) {
            GxRenderTargetSet(GxBuffers_Depth, TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr), 0);
            GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);
        }
    } else {
        GxRenderTargetSet(GxBuffers_Depth, nullptr, 0);

        if (CShadowCache::s_extDynShadow.m_textures[0]) {
            GxRenderTargetSet(GxBuffers_Color, TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr), 0);
            GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);
        }

        if (CShadowCache::s_intDynShadow) {
            GxRenderTargetSet(GxBuffers_Color, TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr), 0);
            GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);
        }
    }

    EGxBuffer buffer;

    if (CShaderEffect::s_usePcfFiltering) {
        buffer = GxBuffers_Depth;

        if (CShadowCache::s_extDynShadow.m_textures[0]) {
            GxRenderTargetSet(GxBuffers_Color, TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr), 0);
        }
    } else {
        buffer = GxBuffers_Color;
        GxRenderTargetSet(GxBuffers_Depth, nullptr, 0);
    }

    for (uint32_t i = 0; i < 3; i++) {
        CShadowBand& band = CShadowCache::s_extShadowBands[i];

        if (band.m_textures[0]) {
            GxRenderTargetSet(buffer, TextureGetGxTex(band.m_textures[0], 1, nullptr), 0);
            GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);
        }

        if (band.m_textures[1]) {
            GxRenderTargetSet(buffer, TextureGetGxTex(band.m_textures[1], 1, nullptr), 0);
            GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);
        }
    }

    GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
    GxRenderTargetSet(GxBuffers_Color, colorTarget, 0);

    if (CShaderEffect::s_usePcfFiltering) {
        GxRsSet(GxRs_ColorWrite, GxColorWrite_All);
        GxRenderTargetSet(GxBuffers_Depth, depthTarget, 0);
    }

    for (uint32_t i = 0; i < 3; i++) {
        CShadowBand& band = CShadowCache::s_extShadowBands[i];
        band.m_lastPos = C3Vector(0.0f, 0.0f, 0.0f);
        band.m_pos = C3Vector(0.0f, 0.0f, 0.0f);
        band.m_updateCount = 0;
        band.m_current = 0;
    }

    CShadowCache::s_needsRebuild = 0;
}

void CShadowCache::PreUpdate(const C3Vector& sunDir) {
    CShadowCache::s_sunDir = sunDir;

    C44Matrix view;
    GxXformView(view);

    C3Vector& dir = CShadowCache::s_sunDir;
    float x = view.c0 * dir.z + view.b0 * dir.y + view.a0 * dir.x;
    float y = view.c1 * dir.z + view.b1 * dir.y + dir.x * view.a1;
    float z = dir.y * view.b2 + dir.z * view.c2 + dir.x * view.a2;
    float scale = 1.0 / CMath::sqrt_(y * y + z * z + x * x);

    CShadowCache::s_sunDirViewSpace.x = x * scale;
    CShadowCache::s_sunDirViewSpace.y = y * scale;
    CShadowCache::s_sunDirViewSpace.z = scale * z;
    CShadowCache::s_sunDirViewSpace.w = 0.0f;
}

void CShadowCache::Init() {
    const bool fitted = CShadowCache::IsFitted();
    CShadowCache::s_shadowSize = 1024;

    if (fitted) {
        CShadowCache::s_shadowSize = CShadowCache::s_fit.size;

        // The largest maps only where the card has the memory for them: each of the maps, the one of the interiors, their
        // colour target, and the layers the newer programs read them from.
        const GxVideoMemory& memory = g_theGxDevicePtr->m_videoMemory;
        const uint64_t side = CShadowCache::s_shadowSize;
        const auto taken = [](uint64_t texels) { return LARGE_MAP_IMAGES * texels * texels * sizeof(uint32_t); };
        // Maps of the same size were just there: there is room for them. Those of another size leave theirs.
        const bool fits = !memory.budget || s_replacedSize == side || (!memory.isShort && memory.used + taken(side) <= memory.budget + std::min<uint64_t>(taken(s_replacedSize), memory.used));

        if (side > LARGE_MAP_SIZE && (s_largeMapsRefused || !fits)) {
            CShadowCache::s_shadowSize = LARGE_MAP_SIZE;
        }

        s_targetsOffCard = memory.targetsOffCard;
    } else if (CShadowCache::s_shadowMode >= SHADOW_HIGH || CShadowCache::s_shadowMode == SHADOW_MEDIUM) {
        CShadowCache::s_shadowSize = 2048;
    }

    CShadowCache::s_mapCount = fitted ? std::min(CShadowCache::s_fit.maps, CShadowCache::NUM_MAPS) : CShadowCache::NUM_MAPS;
    CShadowCache::s_extDynShadow.m_dir = C3Vector(1.0f, 0.0f, 0.0f);

    for (CShadowBand& band : CShadowCache::s_extShadowBands) {
        band.m_dir = C3Vector(1.0f, 0.0f, 0.0f);
    }

    CShadowCache::InitPcfOffsets();

    CShadowCache::s_extDynShadow.m_textures[0] = nullptr;
    CShadowCache::s_extDynShadow.m_textures[1] = nullptr;
    CShadowCache::s_intDynShadow = nullptr;

    for (uint32_t i = 0; i < 3; i++) {
        CShadowCache::s_extShadowBands[i].m_textures[0] = nullptr;
        CShadowCache::s_extShadowBands[i].m_textures[1] = nullptr;
    }

    CGxTexFlags flags(GxTex_Linear, 0, 0, 0, 0, 0, 1, 0, 0, 0);
    EGxTexFormat format;

    if (CShaderEffect::s_usePcfFiltering) {
        format = GxTex_D24X8;
        flags.m_filter = GxTex_Linear;
    } else {
        format = GxTex_R32F;
        flags.m_filter = GxTex_Nearest;
    }

    flags.m_wrapU = 0;
    flags.m_wrapV = 0;
    flags.m_renderTarget = 1;

    uint32_t size = CShadowCache::s_shadowSize;

    if (CShadowCache::s_shadowMode) {
        if (CShaderEffect::s_usePcfFiltering) {
            // The static maps are only kept for the mode that draws every caster each frame: the others spread theirs.
            const bool staticShadows = (CShadowCache::s_shadowMode >= SHADOW_VERY_HIGH || fitted) && CShadowCache::s_useStaticShadows && CShadowCache::s_updateCallback;
            CShadowCache::s_staticMargin = staticShadows ? size / 16 : 0;
            const uint32_t staticSize = size + 2 * CShadowCache::s_staticMargin;

            for (uint32_t i = 0; staticShadows && i < CShadowCache::NUM_MAPS + CShadowCache::NUM_FAR_MAPS; i++) {
                // A map that is not in use has none, nor a spare.
                const uint32_t map = i < CShadowCache::NUM_MAPS ? i : CShadowCache::FirstFarMap() + i - CShadowCache::NUM_MAPS;

                if (map < CShadowCache::s_mapCount && (map >= CShadowCache::s_wholeEachFrame || !fitted)) {
                    CShadowCache::s_staticShadows[i] = TextureCreate(GxTex_NonPow2, staticSize, staticSize, 0, format, format, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
                }
            }

            // The colour target of every map: nothing is written to it, and it has to be as large as the largest of them.
            CShadowCache::s_extDynShadow.m_textures[0] = TextureCreate(staticShadows ? GxTex_NonPow2 : GxTex_2d, staticSize, staticSize, 0, GxTex_Argb8888, GxTex_Argb8888, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
            CShadowCache::s_extDynShadow.m_textures[1] = TextureCreate(GxTex_2d, size, size, 0, format, format, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
        } else {
            CShadowCache::s_extDynShadow.m_textures[0] = TextureCreate(GxTex_2d, size, size, 0, format, format, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
            CShadowCache::s_extDynShadow.m_textures[1] = nullptr;
        }

        CShadowCache::s_intDynShadow = TextureCreate(GxTex_2d, size, size, 0, format, format, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
        CShadowCache::s_extDynShadow.m_radius = 20.0f;

        if (CShadowCache::s_shadowMode > SHADOW_MEDIUM) {
            for (uint32_t i = 0; i < 3; i++) {
                CShadowBand& band = CShadowCache::s_extShadowBands[i];

                if (i + 1 < CShadowCache::s_mapCount) {
                    band.m_textures[0] = TextureCreate(GxTex_2d, size, size, 0, format, format, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
                }

                if (CShadowCache::s_shadowMode < SHADOW_VERY_HIGH && !fitted) {
                    band.m_textures[1] = TextureCreate(GxTex_2d, size, size, 0, format, format, flags, nullptr, ShadowCacheTextureCallback, "ShadowCache", 0);
                }

                band.m_radius = CShadowCache::s_bandRadius[i];
                band.m_updateDistance = CShadowCache::s_bandUpdateDistance[i];
            }
        }
    }

    CShadowCache::ClearBandTextures();
    g_theGxDevicePtr->AddTextureRecreationCallback(CShadowCache::NotifyTexturesRecreate);
    CShadowCache::s_needsRebuild = 0;

    CShadowCache::s_cutoffPlaneDefault.x = 0.0f;
    CShadowCache::s_cutoffPlaneDefault.y = 0.0f;
    CShadowCache::s_cutoffPlaneDefault.z = 0.0f;
    CShadowCache::s_cutoffPlaneDefault.w = 0.0f;
    CShadowCache::s_cutoffPlane.x = 0.0f;
    CShadowCache::s_cutoffPlane.y = 0.0f;
    CShadowCache::s_cutoffPlane.z = 0.0f;
    CShadowCache::s_cutoffPlane.w = 0.0f;
}

int32_t CShadowCache::Update(const C3Vector& pos, BOOL useCullFrustum) {
    // A target that found no room on the card while the maps are the largest: they are what is given back, once and for good.
    if (CShadowCache::s_shadowSize > LARGE_MAP_SIZE && !CShadowCache::s_recreateTextures && g_theGxDevicePtr->m_videoMemory.targetsOffCard != s_targetsOffCard) {
        CGxDevice::Log("Shadows: the card has no room for maps of %u, they are %u wide from now on", CShadowCache::s_shadowSize, LARGE_MAP_SIZE);
        s_largeMapsRefused = true;
        CShadowCache::s_recreateTextures = 1;
    }

    int32_t recreate = CShadowCache::s_recreateTextures;
    uint32_t frame = 0;

    if (recreate) {
        s_replacedSize = CShadowCache::s_extDynShadow.m_textures[1] ? CShadowCache::s_shadowSize : 0;
        CShadowCache::Destroy();
        CShadowCache::Init();
        s_replacedSize = 0;
        recreate = 0;
        CShadowCache::s_recreateTextures = 0;
    }

    if (!CShadowCache::s_matrixCallback || !CShadowCache::s_frustumCallback || !CShadowCache::s_queryCallback || !CShadowCache::s_renderCallback) {
        return 0;
    }

    if (recreate) {
        return 1;
    }

    EShadowMode mode = CShadowCache::s_shadowMode;

    if (mode < SHADOW_LOW) {
        return 1;
    }

    if (CShadowCache::UsesUpdateCallback()) {
        CGxTex* oldDepth = nullptr;
        GxRsSet(GxRs_ColorWrite, GxColorWrite_None);
        g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Depth, oldDepth);

        if (CShadowCache::s_needsRebuild) {
            CShadowCache::ClearBandTextures();
        }

        CShadowCache::s_updateCallback(pos, useCullFrustum);
        GxRsSet(GxRs_ColorWrite, GxColorWrite_All);
        GxRenderTargetSet(GxBuffers_Depth, oldDepth, 0);
        return 1;
    }

    CShadowCache::s_extDynShadow.m_sunDir = CShadowCache::s_sunDir;

    for (CShadowBand& band : CShadowCache::s_extShadowBands) {
        band.m_sunDir = CShadowCache::s_sunDir;
    }

    CShadowCacheQueryData data;
    CShadowCache::s_frameCounter++;

    float radius = CShadowCache::s_extDynShadow.m_radius;
    data.m_radius[0] = radius;

    float size = CShadowCache::s_shadowSize;
    CShadowCache::s_extDynShadow.m_lastPos = pos;
    data.m_pos[0] = pos;

    float texel = 1.0 / size;
    CShadowCache::s_extDynShadow.m_lastPos.x = floor(size * CShadowCache::s_extDynShadow.m_lastPos.x + 0.5) * texel;
    CShadowCache::s_extDynShadow.m_lastPos.y = floor(CShadowCache::s_extDynShadow.m_lastPos.y * size + 0.5) * texel;

    CGxTex* depthTarget = nullptr;

    if (CShaderEffect::s_usePcfFiltering) {
        GxRsSet(GxRs_ColorWrite, GxColorWrite_None);
        g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Depth, depthTarget);
    }

    data.m_bounds[0][0] = -radius;
    data.m_bounds[0][2] = -radius;
    data.m_bounds[0][1] = radius;
    data.m_bounds[0][3] = radius;
    data.m_texBounds[0][0] = 0.0f;
    data.m_texBounds[0][1] = 1.0f;
    data.m_texBounds[0][3] = 1.0f;
    data.m_texBounds[0][2] = 0.0f;

    CShadowCache::s_frustumCallback(data.m_frustums[0], data.m_matrices[0], CShadowCache::s_extDynShadow.m_dir, data, 0);
    data.m_frustums[0].Extents(data.m_extents[0]);

    CShadowCache::s_extDynShadow.m_dir = C3Vector(1.0f, 0.0f, 0.0f);

    CShadowCache::s_extDynShadowCullRect.minY = data.m_cullRects[0].minY;
    CShadowCache::s_extDynShadowCullRect.minX = data.m_cullRects[0].minX;
    CShadowCache::s_extDynShadowCullRect.maxY = data.m_cullRects[0].maxY;
    CShadowCache::s_extDynShadowCullRect.maxX = data.m_cullRects[0].maxX;

    data.m_lastBand = 0;

    if (mode >= SHADOW_VERY_HIGH) {
        frame = CShadowCache::s_frameCounter;
    }

    data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_INTERIOR;
    data.m_useFrustum = 0;
    CShadowCache::s_queryCallback(data, frame);

    CGxTex* target = TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr);
    CGxTex* colorTarget = nullptr;

    if (CShaderEffect::s_usePcfFiltering) {
        target = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);
        colorTarget = TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr);
    }

    CShadowCache::s_renderCallback(data, 0, target, colorTarget, CShadowCache::s_extDynShadow.m_dir);

    if (useCullFrustum) {
        data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_UNITS;

        if (mode > SHADOW_HIGH) {
            data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_BILLBOARDED | CShadowCacheQueryData::QUERY_STATIC;
        } else if (mode > SHADOW_MEDIUM) {
            data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_BILLBOARDED;
        }

        CShadowCache::s_queryCallback(data, frame);

        target = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);
        colorTarget = nullptr;

        if (CShaderEffect::s_usePcfFiltering) {
            colorTarget = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[1], 1, nullptr);
        }

        CShadowCache::s_renderCallback(data, 0, target, colorTarget, CShadowCache::s_extDynShadow.m_dir);
    }

    if (mode > SHADOW_MEDIUM) {
        if (CShadowCache::s_needsRebuild) {
            CShadowCache::ClearBandTextures();
        }

        if (useCullFrustum || mode < SHADOW_VERY_HIGH) {
            BOOL useBandCull = 0;
            CFrustum frustum;

            if (mode < SHADOW_VERY_HIGH) {
                data.m_useFrustum = 0;
            } else {
                useBandCull = 1;
                frustum = data.m_frustums[0];
                frustum.InvertPlanes();
                data.m_useFrustum = 1;
            }

            CShadowCache::GatherBands(data, pos, frustum, useBandCull);
            CShadowCache::RenderBands(data);
        }
    }

    if (CShaderEffect::s_usePcfFiltering) {
        GxRsSet(GxRs_ColorWrite, GxColorWrite_All);
        GxRenderTargetSet(GxBuffers_Depth, depthTarget, 0);
    }

    return 1;
}

int32_t CShadowCache::Initialize() {
    CShadowCache::Init();
    return 1;
}
