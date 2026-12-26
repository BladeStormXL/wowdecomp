#include "game/world/buildings/BuildingData.h"
#include "game/world/shadows/ShadowQuery.h"
#include "game/world/shadows/ShadowMaps.h"
#include "engine/math/Color.h"
#include "game/world/map/MapDefs.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/storm/storm.h"
#include <algorithm>
#include <cmath>
#include "engine/models/M2Light.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/world/camera/Camera.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/buildings/CPortalView.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/map/CMap.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/World.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/math/geometry/CRect.h"
#include "game/world/buildings/CMapObj.h"
#include "engine/models/M2Shared.h"
#include "engine/math/geometry/CFrustum.h"
#include "game/world/map/MapEntity.h"
#include "engine/math/geometry/CiRect.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/map/CMapBaseObjLink.h"
#include <cfloat>
#include "game/world/visibility/CWorldSceneRender.h"
#include "engine/graphics/util/GxuScene.h"
#include "engine/models/M2Scene.h"
#include "engine/math/cmath.h"
#include "game/world/liquid/Liquid.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/models/M2Model.h"
#include "game/ui/input/Cursor.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/shadows/ShadowQuery.h"
#include "game/world/visibility/SortTable.h"
#include "engine/graphics/device/CGxMatrixStack.h"
#include "engine/math/C44Matrix.h"
#include "game/app/DebugFeatures.h"

uint8_t CShadowQuery::s_stamp;

float CShadowQuery::s_slopeBias;

static uint32_t s_maxTexturedBatches;

static uint32_t s_maxUntexturedBatches;

float CShadowQuery::s_cutoffHeight;

ShadowQueryBuffers CShadowQuery::s_bandBuffers[3];

void CWorldScene::BuildViewMatrices(const C3Vector& position) {
    C44Matrix view;
    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    view = viewStack.m_mtx[viewStack.m_level];
    C44Matrix projection;
    projection = g_theGxDevicePtr->m_projection;
    C44Matrix viewProjection = view * projection;
    C3Vector normal = TransformDirection(C3Vector(0.0f, 0.0f, 1.0f), view);
    normal.Normalize();
    C3Vector relative = position - CWorldScene::s_activeWorldView;
    C3Vector projected = relative * viewProjection;
    CShadowCache::s_cutoffPlane.x = normal.x;
    CShadowCache::s_cutoffPlane.y = normal.y;
    CShadowCache::s_cutoffPlane.z = normal.z;
    CShadowCache::s_cutoffPlane.w = -(normal.x * projected.x + normal.y * projected.y + normal.z * projected.z);
    CShadowQuery::s_cutoffHeight = position.z + 2.0f;
}

void CShadowQuery::Initialize() {
    CShadowCache::SetMatrixCallback(CShadowQuery::MatrixCallback);
    CShadowCache::SetFrustumCallback(CShadowQuery::FrustumCallback);
    CShadowCache::SetQueryCallback(CShadowQuery::QueryCallback);
    CShadowCache::SetRenderCallback(CShadowQuery::RenderCallback);
    CShadowCache::SetUpdateCallback(CShadowMaps::Update);

    g_shadowCull = CVar::Register("shadowCull", "enable shadow frustum culling", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    g_shadowScissor = CVar::Register("shadowScissor", "enable scissoring when rendering shadowmaps", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    g_shadowInstancing = CVar::Register("shadowInstancing", "enable instancing when rendering shadowmaps", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    g_shadowStaticMaps = CVar::Register("shadowStaticMaps", "keep the shadows of what does not move from frame to frame: 0 none, 1 or 2 the two far maps, 3 the last map, 4 all", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);

    g_shadowFitView = CVar::Register("shadowFitView", "fit the shadow maps of the sun to what the camera sees, 0 for squares around the player", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    g_shadowMaps = CVar::Register("shadowMaps", "the most shadow maps of the sun fitted to the view (1-4)", CVAR_FLAGS::CVAR_ARCHIVE, "4", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    g_shadowTextureSize = CVar::Register("shadowTextureSize", "the most texels on a side of a shadow map of the sun fitted to the view (256-4096)", CVAR_FLAGS::CVAR_ARCHIVE, "2048", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    g_shadowSoft = CVar::Register("shadowSoft", "how wide the soft edges of the shadows of the sun are (0-2), 0 for hard ones", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);

    CShadowCache::Initialize();
}

/// Where the shadows of the sun end, in yards along the view: where the widest square around the player ends.
static const float REACH = 640.0f;
/// How wide a soft edge is (ShadowFit::softEdge), by shadowSoft: none, as in the pictures of the newer client, near and far casters
/// alike, and about twice that.
static const float SOFT_EDGES[3] = { 0.0f, 0.22f, 0.45f };
/// How far around a place the programs read a fitted map, in texels: the widest of their rings, and the filter.
static const float READ_TEXELS = 6.0f;

/// What the level of the shadows gives of the maps fitted to the view, lowered by each setting of its own.
static ShadowFit FindFit() {
    static CVar* s_blend;

    if (!s_blend) {
        s_blend = CVar::Lookup("shadowBlendCascades");
    }

    ShadowFit fit;
    const EShadowMode mode = CShadowCache::s_shadowMode;
    fit.on = g_shadowFitView->m_intValue != 0 && mode >= SHADOW_MEDIUM_HIGH;
    fit.maps = mode == SHADOW_MEDIUM_HIGH ? 3 : CShadowCache::NUM_MAPS;
    // As the squares around the player have it at each level, and twice that at the highest where shadowTextureSize allows it. The
    // near maps get texels as large as a soft edge asks, so 4096 is only finer far away and with hard edges.
    fit.size = mode >= SHADOW_VERY_HIGH ? 4096 : mode >= SHADOW_HIGH ? 2048 : 1024;
    fit.soft = mode > SHADOW_MEDIUM_HIGH;
    fit.blend = true;
    fit.reach = REACH;

    fit.maps = std::min(fit.maps, static_cast<uint32_t>(std::clamp(g_shadowMaps->m_intValue, 1, static_cast<int32_t>(CShadowCache::NUM_MAPS))));

    // The static maps and their tiles are laid for sizes that halve.
    while (fit.size > 256 && static_cast<int32_t>(fit.size) > g_shadowTextureSize->m_intValue) {
        fit.size /= 2;
    }

    fit.softEdge = fit.soft ? SOFT_EDGES[std::clamp(g_shadowSoft->m_intValue, 0, 2)] : 0.0f;
    fit.soft = fit.softEdge > 0.0f;
    fit.blend = !s_blend || s_blend->m_intValue != 0;
    return fit;
}

void CShadowQuery::FreeBuffers() {
    for (ShadowQueryBuffers* buffers = CShadowQuery::s_bandBuffers; buffers < CShadowQuery::s_bandBuffers + sizeof(CShadowQuery::s_bandBuffers) / sizeof(CShadowQuery::s_bandBuffers[0]); buffers++) {
        if (buffers->m_groups) {
            SMemFree(buffers->m_groups, nullptr, 0, 0);
        }

        if (buffers->m_groupMatrices) {
            SMemFree(buffers->m_groupMatrices, nullptr, 0, 0);
        }

        delete[] buffers->m_untextured.m_batches;
        delete[] buffers->m_textured.m_batches;
    }
}

static void GetViewerPosition(C3Vector* position) {
    *position = DayNight::GetInfo()->cameraPos;
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return;
    }

    CGObject_C* object = ClntObjMgrObjectPtr(camera->m_targetGUID, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        *position = object->GetPosition();
    }
}

void CShadowQuery::Update() {
    C3Vector direction = CMap::s_mapLight->light.m_dir;
    BOOL useCullFrustum = CWorldScene::frustumPortalView.m_maxViewDepth >= 0.0f || CWorldScene::s_hasPendingExteriorGroups;
    float z = direction.z * 5.0f;

    if (z < -1.2f) {
        z = -1.2f;
    }

    float inv = 1.0f / CMath::sqrt_(direction.y * direction.y + direction.x * direction.x + z * z);
    direction.x = direction.x * inv;
    direction.y = direction.y * inv;
    direction.z = z * inv;
    CShadowCache::PreUpdate(direction);
    C3Vector viewer(0.0f, 0.0f, 0.0f);
    GetViewerPosition(&viewer);
    CShadowCache::SetDebugParams(1.0f, 0);
    const ShadowFit fit = FindFit();
    const int32_t kept = g_shadowStaticMaps->m_intValue;
    // The near maps have few casters and move with every turn of the camera: keeping them costs more than drawing them. A far
    // map that is kept has to hold the view wherever the camera turns, so it is coarser than one fitted to the view, by 1.41.
    // Drawing the far maps whole each frame costs half as much again as the rest of the frame where there is much to cast,
    // and their shadows then creep as the player walks: every level keeps them.
    const uint32_t farMaps = fit.maps > 2 ? fit.maps - 2 : std::min(fit.maps, 1u);
    const uint32_t lastMap = fit.maps ? fit.maps - 1 : 0;
    CShadowCache::SetUseStaticShadows(kept != 0, kept == 4 ? 0 : kept == 3 ? lastMap : farMaps);
    CShadowCache::SetFit(fit);
    CShadowCache::Update(viewer, useCullFrustum);
    CShadowCache::PostUpdate();
}

void CShadowQuery::MatrixCallback(C3Vector& center, float radius, C44Matrix& matrix, C3Vector& direction, int32_t band) {
    if (radius <= 0.0f) {
        return;
    }

    C44Matrix ortho;
    C44Matrix view;
    C44Matrix inverseView;
    C44Matrix lookAt;
    C3Vector eye(0.0f, 0.0f, 0.0f);
    C3Vector target(0.0f, 0.0f, 0.0f);
    C3Vector camera(0.0f, 0.0f, 0.0f);
    CGWorldFrame::GetCameraPosition(&camera);

    eye.x = center.x - CShadowCache::s_sunDir.x * 2000.0f - camera.x;
    eye.y = center.y - CShadowCache::s_sunDir.y * 2000.0f - camera.y;
    eye.z = center.z - 2000.0f * CShadowCache::s_sunDir.z - camera.z;
    target.x = center.x - camera.x;
    target.y = center.y - camera.y;
    target.z = center.z - camera.z;

    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[GxXform_View];
    view = stack.m_mtx[stack.m_level];
    C44Matrix copy = view;
    float determinant = copy.Determinant();
    view = copy.Inverse(determinant);
    inverseView = view;

    GxuXformCreateOrtho(-radius, radius, -radius, radius, 1.0f, 4000.0f, ortho);
    GxuXformCreateLookAtXXX(eye, target, direction, lookAt);
    matrix = inverseView * lookAt * ortho;

    C44Matrix depth = inverseView * lookAt;
    matrix.a2 = depth.a2;
    matrix.b2 = depth.b2;
    matrix.c2 = depth.c2;
    matrix.d2 = depth.d2;

    // A fitted map is read with the depths it holds, which start at the near plane of the light.
    if (CShadowCache::IsFitted() && band != CShadowCache::INTERIOR_BAND) {
        matrix.d2 = depth.d2 - (1.0f + CShadowCache::s_depthOffsets[band + 1]);
        return;
    }

    float bias = CShaderEffect::s_usePcfFiltering ? 0.5f : 0.0f;
    float scale;

    if (band == 0) {
        scale = 2.0f;
    } else if (band == 1) {
        matrix.d2 = depth.d2 - (bias + 4.0f * 0.2f);
        return;
    } else if (band == 2) {
        matrix.d2 = depth.d2 - (bias + 8.0f * 0.2f);
        return;
    } else {
        scale = 0.5f;
    }

    matrix.d2 = depth.d2 - (bias + scale * 0.2f);
}

void CShadowQuery::FrustumCallback(CFrustum& frustum, C44Matrix& matrix, const C3Vector& direction, CShadowCacheQueryData& data, int32_t band) {
    C3Vector& pos = data.m_pos[band];
    float* bounds = data.m_bounds[band];
    C3Vector eye;
    eye.x = pos.x - CShadowCache::s_sunDir.x * 2000.0f;
    eye.y = pos.y - CShadowCache::s_sunDir.y * 2000.0f;
    eye.z = pos.z - 2000.0f * CShadowCache::s_sunDir.z;

    GxuXformCreateOrtho(bounds[0], bounds[1], bounds[2], bounds[3], 1.0f, 4000.0f, matrix);

    C44Matrix view;
    C3Vector corners[8];

    for (uint32_t i = 0; i < 8; i++) {
        corners[i] = C3Vector(0.0f, 0.0f, 0.0f);
    }

    GxuXformCreateLookAtXXX(eye, pos, direction, view);
    GxuXformCalcFrustumCorners(view, matrix, corners);
    frustum.CalcPlanesFromCorners(corners);
    frustum.InvertPlanes();
    frustum.SwapCorners();

    CRect& rect = data.m_cullRects[band];
    rect.minY = -1.0f;
    rect.minX = -1.0f;
    rect.maxY = 1.0f;
    rect.maxX = 1.0f;

    CFrustum& cull = data.m_bandFrustums[band];
    cull = frustum;

    if (data.m_queryFlags[band] == CShadowCacheQueryData::QUERY_STATIC || !g_shadowCull->m_intValue) {
        return;
    }

    CFrustum clip = CWorldScene::s_clipFrustum;
    clip.Transform(view * matrix);
    CAaBox box = CAaBox::Bounding(clip.corners, 8);

    if (CShadowCache::IsFitted()) {
        // What is seen at the edge is shaded from what is beside it too.
        const float around = CShadowCache::s_fit.softEdge / (ShadowFit::DISC_EDGE * bounds[1]) + 2.0f * READ_TEXELS / static_cast<float>(CShadowCache::s_shadowSize);
        box.b = box.b - C3Vector(around, around, 0.0f);
        box.t = box.t + C3Vector(around, around, 0.0f);
    }

    box.b = C3Vector::Max(box.b, C3Vector(-1.0f, -1.0f, -1.0f));
    box.b = C3Vector::Min(box.b, C3Vector(1.0f, 1.0f, 1.0f));
    box.t = C3Vector::Max(box.t, C3Vector(-1.0f, -1.0f, -1.0f));
    box.t = C3Vector::Min(box.t, C3Vector(1.0f, 1.0f, 1.0f));

    if (box.IsValid()) {
        C44Matrix ortho;
        GxuXformCreateOrtho(-(bounds[0] * box.b.x), bounds[1] * box.t.x, -(bounds[2] * box.b.y), box.t.y * bounds[3], 1.0f, 4000.0f, ortho);
        GxuXformCalcFrustumCorners(view, ortho, corners);
        cull.CalcPlanesFromCorners(corners);
        cull.InvertPlanes();
        cull.SwapCorners();
        rect.minX = box.b.x;
        rect.maxX = box.t.x;
        rect.minY = -box.t.y;
        rect.maxY = -box.b.y;
    }
}

void CShadowQuery::AllocBuffers() {
    for (uint32_t i = 0; i < 3; i++) {
        ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[i];
        buffers.m_groupCount = 0;
        buffers.m_untextured.m_count = 0;
        buffers.m_untextured.m_maxCount = 0x2000;
        buffers.m_textured.m_count = 0;
        buffers.m_textured.m_maxCount = 0x2000;

        if (!buffers.m_groups) {
            buffers.m_groups = static_cast<CMapObjGroup**>(SMemAlloc(0x800 * sizeof(CMapObjGroup*), __FILE__, __LINE__, 0));
        }

        if (!buffers.m_groupMatrices) {
            buffers.m_groupMatrices = static_cast<C44Matrix**>(SMemAlloc(0x800 * sizeof(C44Matrix*), __FILE__, __LINE__, 0));
        }

        if (!buffers.m_untextured.m_batches) {
            buffers.m_untextured.m_batches = static_cast<CModelBatch*>(SMemAlloc(sizeof(CModelBatch) * 0x2000, __FILE__, __LINE__, 0));
        }

        if (!buffers.m_textured.m_batches) {
            buffers.m_textured.m_batches = static_cast<CModelBatch*>(SMemAlloc(sizeof(CModelBatch) * 0x2000, __FILE__, __LINE__, 0));
        }
    }
}

int32_t CShadowQuery::QueryCallback(CShadowCacheQueryData& data, uint32_t frame) {
    CShadowQuery::AllocBuffers();

    if (!++CShadowQuery::s_stamp) {
        CShadowQuery::s_stamp = 1;
    }

    int32_t flags = 0;

    for (int32_t i = 0; i <= data.m_lastBand; i++) {
        flags |= data.m_queryFlags[i];
    }

    CShadowQuery::GatherShadowCasters(data, 0, data.m_lastBand);

    if (data.m_useFrustum) {
        if (flags & CShadowCacheQueryData::QUERY_WORLD_MASK) {
            CFrustum& frustum = data.m_frustums[data.m_lastBand];
            C3Vector center(0.0f, 0.0f, 0.0f);
            center.x = frustum.corners[0].x;
            center.y = frustum.corners[0].y;
            center.z = frustum.corners[0].z;
            center.x = center.x + frustum.corners[3].x;
            center.y = center.y + frustum.corners[3].y;
            center.z = center.z + frustum.corners[3].z;
            center.x = center.x + frustum.corners[1].x;
            center.y = center.y + frustum.corners[1].y;
            center.z = center.z + frustum.corners[1].z;
            center.x = center.x + frustum.corners[2].x;
            center.y = center.y + frustum.corners[2].y;
            center.z = center.z + frustum.corners[2].z;
            center.x = center.x * 0.25f;
            center.y = center.y * 0.25f;
            center.z = center.z * 0.25f;
            CWorldScene::CreateOcclusionVolumes(&center, frustum.corners, 1);
            CShadowQuery::QueryMapObjDefs(data, 0, data.m_lastBand);
            CShadowQuery::QueryTerrain(data, 0, data.m_lastBand);
        }
    } else {
        for (int32_t band = 0; band <= data.m_lastBand; band++) {
            if (flags & CShadowCacheQueryData::QUERY_WORLD_MASK) {
                CWorldOcclusion::ClearVolumes();
                CShadowQuery::QueryMapObjDefsBand(data, band);
                CShadowQuery::QueryTerrainBand(data, band);
            }
        }
    }

    return 1;
}

int32_t CShadowQuery::RenderCallback(CShadowCacheQueryData& data, int32_t band, CGxTex* target, CGxTex* colorTarget, C3Vector& direction) {
    ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

    if (!buffers.m_groupCount && !buffers.m_untextured.m_count && !buffers.m_textured.m_count) {
        CShadowQuery::Clear(target, colorTarget, data.m_texBounds[band]);
        return 1;
    }

    CShadowQuery::RenderCasters(data, band, target, colorTarget, direction, true);
    return 1;
}

void CShadowQuery::RenderCasters(CShadowCacheQueryData& data, int32_t band, CGxTex* target, CGxTex* colorTarget, C3Vector& direction, bool clear) {
    ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

    if (colorTarget) {
        GxRenderTargetSet(GxBuffers_Depth, colorTarget, 0);
    }

    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_Culling, 0);
    // The last one of the fitted maps stays in s_slopeBias once they are no longer in use.
    g_theGxDevicePtr->DeviceSetDepthSlopeBias(CShadowCache::IsFitted() ? CShadowQuery::s_slopeBias : 0.0f);
    CShaderEffect::SetTexMtx_Identity(0);

    C44Matrix projection;
    C3Vector eye(0.0f, 0.0f, 0.0f);
    C3Vector center(0.0f, 0.0f, 0.0f);
    C44Matrix lookAt;
    C44Matrix view;
    C44Matrix inverseView;
    C3Vector camera(0.0f, 0.0f, 0.0f);
    CGxTex* oldTarget;
    g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, oldTarget);
    GxRsSet(GxRs_Fog, 0);

    CShaderEffect* effect = CShaderEffectManager::GetEffect("ShadowMapRenderSL");
    CGWorldFrame::GetCameraPosition(&camera);
    C3Vector& pos = data.m_pos[band];
    eye.x = pos.x - CShadowCache::s_sunDir.x * 2000.0f - camera.x;
    eye.y = pos.y - CShadowCache::s_sunDir.y * 2000.0f - camera.y;
    eye.z = pos.z - 2000.0f * CShadowCache::s_sunDir.z - camera.z;
    center.x = pos.x - camera.x;
    center.y = pos.y - camera.y;
    center.z = pos.z - camera.z;

    C44Matrix translation;
    translation.d0 = -camera.x;
    translation.d1 = -camera.y;
    translation.d2 = -camera.z;

    CGxDevice* device = g_theGxDevicePtr;
    projection = device->m_projection;
    float viewportMinX = device->m_viewport.x.l;
    float viewportMaxX = device->m_viewport.x.h;
    float viewportMinY = device->m_viewport.y.l;
    float viewportMaxY = device->m_viewport.y.h;
    float viewportMinZ = device->m_viewport.z.l;
    float viewportMaxZ = device->m_viewport.z.h;
    GxXformSetViewport(data.m_texBounds[band][0], data.m_texBounds[band][1], data.m_texBounds[band][2], data.m_texBounds[band][3], 0.0f, 1.0f);

    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[GxXform_View];
    view = stack.m_mtx[stack.m_level];
    C44Matrix copy = view;
    float determinant = copy.Determinant();
    inverseView = copy.Inverse(determinant);

    effect->SetCurrent();
    float constants[4] = { 0.0f, 0.0f, 0.0f, 0.00025f };
    CShadowCache::SetShadowScale(0.00025f);
    g_theGxDevicePtr->ShaderConstantsSet(GxSh_Pixel, 0, constants, 1);
    CShaderEffect::s_shadowValue = CShadowCache::GetShadowValue();
    g_theGxDevicePtr->XformSetProjection(data.m_matrices[band]);
    CShaderEffect::UpdateProjMatrix();
    GxRsSet(GxRs_ScissorTest, 0);
    g_theGxDevicePtr->DeviceSetRenderTarget(GxBuffers_Color, target, 0);
    if (clear) {
        GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector(COLOR_WHITE_BGRA));
    }

    if (g_shadowScissor->m_intValue) {
        GxRsSet(GxRs_ScissorTest, 1);
        CRect& rect = data.m_cullRects[band];
        CRect scissor;
        scissor.minY = (rect.minY + 1.0f) * 0.5f;
        scissor.minX = (rect.minX + 1.0f) * 0.5f;
        scissor.maxY = (rect.maxY + 1.0f) * 0.5f;
        scissor.maxX = 0.5f * (rect.maxX + 1.0f);
        g_theGxDevicePtr->SetScissor(scissor);
    }

    GxuXformCreateLookAtXXX(eye, center, direction, lookAt);
    g_theGxDevicePtr->XformSetView(lookAt);
    C44Matrix texMatrix = (inverseView * lookAt).Transpose();
    g_theGxDevicePtr->ShaderConstantsSet(GxSh_Vertex, 14, &texMatrix.a0, 3);

    if (buffers.m_groupCount) {
        CMapObj::RenderMapObjGroupsShadowMap(buffers.m_groups, buffers.m_groupCount, buffers.m_groupMatrices, translation, data.m_frustums[band]);
    }

    if (buffers.m_untextured.m_count || buffers.m_textured.m_count) {
        if (g_shadowInstancing->m_intValue) {
            buffers.m_untextured.Optimize();
            buffers.m_textured.Optimize();
        }

        if (buffers.m_untextured.m_count > s_maxUntexturedBatches) {
            s_maxUntexturedBatches = buffers.m_untextured.m_count;
        }

        if (buffers.m_textured.m_count > s_maxTexturedBatches) {
            s_maxTexturedBatches = buffers.m_textured.m_count;
        }

        CM2Model::RenderModelBatchesShadowMap(buffers.m_untextured, buffers.m_textured);
    }

    g_theGxDevicePtr->RsPop();
    g_theGxDevicePtr->DeviceSetDepthSlopeBias(0.0f);
    GxXformSetViewport(viewportMinX, viewportMaxX, viewportMinY, viewportMaxY, viewportMinZ, viewportMaxZ);
    g_theGxDevicePtr->XformSetView(view);
    GxRsSet(GxRs_ScissorTest, 0);
    g_theGxDevicePtr->DeviceSetRenderTarget(GxBuffers_Color, oldTarget, 0);
    g_theGxDevicePtr->XformSetProjection(projection);
    CShaderEffect::UpdateProjMatrix();
}

void CShadowQuery::GatherShadowCasters(CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand) {
    float maxRadius[3];
    float minRadius[3];
    maxRadius[0] = 10000.0f;

    if ((data.m_queryFlags[0] & CShadowCacheQueryData::QUERY_WORLD_MASK) == CShadowCacheQueryData::QUERY_BILLBOARDED) {
        maxRadius[0] = 25.0f;
    }

    minRadius[0] = 0.25f;
    maxRadius[1] = 10000.0f;
    minRadius[1] = 2.0f;
    maxRadius[2] = 10000.0f;
    minRadius[2] = 10.0f;

    for (CMapEntity* entity = CMap::entityList.Head(); entity; entity = CMap::entityList.Next(entity)) {
        if (entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_HIDDEN) {
            continue;
        }

        CM2Model* model = entity->model;

        if (!model) {
            continue;
        }

        BOOL isUnit = 1;

        if (!(entity->GetType() & CMapBaseObj::Type_Entity) || (entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LINK_MULTIPLE_WMO_GROUPS)) {
            isUnit = 0;
        }

        uint32_t doodad = (model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) ? model->m_shared->m_billboardBoneCount : 0;

        for (int32_t band = firstBand; band <= lastBand; band++) {
            int32_t queryFlags = data.m_queryFlags[band];
            uint32_t flags;

            if (queryFlags & CShadowCacheQueryData::QUERY_INTERIOR) {
                if (!isUnit) {
                    continue;
                }

                flags = entity->flags;

                if (flags & MAPOBJ_FLAG_EXTERIOR) {
                    continue;
                }

                if (CShadowQuery::s_cutoffHeight < entity->position.z) {
                    continue;
                }
            } else {
                flags = entity->flags;

                if (flags & MAPOBJ_FLAG_INTERIOR) {
                    if (!(entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT)) {
                        continue;
                    }

                    if (CShadowQuery::s_cutoffHeight < entity->position.z) {
                        continue;
                    }
                }
            }

            int32_t wanted;

            if (isUnit) {
                wanted = queryFlags & CShadowCacheQueryData::QUERY_UNITS;
            } else if (doodad) {
                wanted = queryFlags & CShadowCacheQueryData::QUERY_BILLBOARDED;
            } else {
                wanted = queryFlags & CShadowCacheQueryData::QUERY_STATIC;
            }

            if (!wanted) {
                continue;
            }

            CAaBox& extents = data.m_extents[band];
            CAaBox& bbox = entity->bbox;

            if (extents.Intersects(bbox) && minRadius[band] <= entity->sphere.r && ((flags & MAPOBJ_FLAG_SHADOW_20000) || maxRadius[band] >= entity->sphere.r)) {
                if (data.m_bandFrustums[band].Cull(bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(bbox) != WorldCull_notOutside)) {
                    model->GatherModelBatchesShadowMap(CShadowQuery::s_bandBuffers[band].m_untextured, CShadowQuery::s_bandBuffers[band].m_textured);
                    CShadowMaps::OnMovingCaster(band, bbox);
                }
            }
        }
    }
}

void CShadowQuery::Clear(CGxTex* target, CGxTex* depthTarget, float* rect) {
    CGxTex* oldTarget = nullptr;
    g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, oldTarget);
    CGxDevice* device = g_theGxDevicePtr;
    float viewportMinX = device->m_viewport.x.l;
    float viewportMaxX = device->m_viewport.x.h;
    float viewportMinY = device->m_viewport.y.l;
    float viewportMaxY = device->m_viewport.y.h;
    float viewportMinZ = device->m_viewport.z.l;
    float viewportMaxZ = device->m_viewport.z.h;
    GxRenderTargetSet(GxBuffers_Depth, depthTarget, 0);
    GxRenderTargetSet(GxBuffers_Color, target, 0);
    GxXformSetViewport(rect[0], rect[1], rect[2], rect[3], 0.0f, 1.0f);
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector(COLOR_WHITE_BGRA));
    GxXformSetViewport(viewportMinX, viewportMaxX, viewportMinY, viewportMaxY, viewportMinZ, viewportMaxZ);
    GxRenderTargetSet(GxBuffers_Color, oldTarget, 0);
}

void CShadowQuery::GetSize(CShadowCacheQueryData& data, int32_t band, float* minSize, float* maxSize) {
    *maxSize = 10000.0f;

    if (band == 0) {
        if ((data.m_queryFlags[0] & CShadowCacheQueryData::QUERY_WORLD_MASK) == CShadowCacheQueryData::QUERY_BILLBOARDED) {
            *maxSize = 25.0f;
            *minSize = 0.25f;
            return;
        }

        *minSize = 0.25f;
        return;
    }

    if (band < 1) {
        *minSize = 0.25f;
        return;
    }

    *minSize = band >= 2 ? 10.0f : 2.0f;
}

bool CWorldScene::IsBeyondFadeDistance(const C3Vector& position, uint32_t fadeLevel) {
    float dz = position.z - CWorldScene::s_activeWorldView.z;
    float dy = position.y - CWorldScene::s_activeWorldView.y;
    float dx = position.x - CWorldScene::s_activeWorldView.x;
    return dx * dx + (dy * dy + dz * dz) > CWorldScene::s_fadeDistMinSqr[fadeLevel];
}

void CShadowQuery::GetChunkRect(const CAaBox& box, CiRect& rect) {
    float minY = -(box.t.x - 17066.666f);
    float minX = -(box.t.y - 17066.666f);
    float maxY = -(box.b.x - 17066.666f);
    float maxX = -(box.b.y - 17066.666f);

    if (minX < 0.0f) {
        minX = 0.0f;
    }

    if (minY < 0.0f) {
        minY = 0.0f;
    }

    if (maxX >= 34133.332f) {
        maxX = 34132.332f;
    }

    if (maxY >= 34133.332f) {
        maxY = 34132.332f;
    }

    int32_t cellMaxX = CMath::fint_(maxX * OO_COORD_TO_SUBCHUNK - 0.5f);
    int32_t cellMaxY = CMath::fint_(maxY * OO_COORD_TO_SUBCHUNK - 0.5f);
    int32_t cellMinX = CMath::fint_(minX * OO_COORD_TO_SUBCHUNK - 0.5f);
    int32_t cellMinY = CMath::fint_(minY * OO_COORD_TO_SUBCHUNK - 0.5f);
    rect.minY = cellMinY >> 3;
    rect.minX = cellMinX >> 3;
    rect.maxY = cellMaxY >> 3;
    rect.maxX = cellMaxX >> 3;
}

void CShadowQuery::QueryMapObjDefsBand(CShadowCacheQueryData& data, int32_t band) {
    float minSize;
    float maxSize;
    CShadowQuery::GetSize(data, band, &minSize, &maxSize);

    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.Next(def)) {
        uint32_t flags = def->flags;

        if (flags & MAPOBJ_FLAG_DISABLED) {
            continue;
        }

        float maxDoodadSize = maxSize;
        int32_t interior = 0;
        int32_t castDoodads = 0;
        int32_t castOther = 0;

        if (flags & MAPOBJ_FLAG_NO_DEPTH_SORT) {
            if (!(data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_BILLBOARDED)) {
                continue;
            }

            maxDoodadSize = 100000.0f;
            castDoodads = 1;
            castOther = 1;
            interior = 1;
        } else {
            int32_t queryFlags = data.m_queryFlags[band];

            if (queryFlags & CShadowCacheQueryData::QUERY_STATIC) {
                castOther = 1;
            }

            if (queryFlags & CShadowCacheQueryData::QUERY_BILLBOARDED) {
                castDoodads = 1;
            }
        }

        CAaBox& extents = data.m_extents[band];

        if (!extents.Intersects(def->bbox)) {
            continue;
        }

        if (!data.m_bandFrustums[band].Cull(def->bbox) || (data.m_useCullFrustum[band] && data.m_cullFrustums[band].CullInv(def->bbox) == WorldCull_notOutside)) {
            continue;
        }

        uint32_t groupCount = def->defGroups.m_count == 0xFFFFFFFF ? def->defGroups.m_dynamic.m_count : def->defGroups.m_count;

        for (uint32_t i = 0; i < groupCount; i++) {
            CMapObjDefGroup* defGroup = def->defGroups[i];
            CMapObjGroup* group = def->mapObj->GetGroup(i, 0);

            if (!group || !(group->flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK)) {
                continue;
            }

            if (!extents.Intersects(defGroup->aaBox) || !data.m_bandFrustums[band].Cull(defGroup->aaBox)) {
                continue;
            }

            if (data.m_useCullFrustum[band] && data.m_cullFrustums[band].CullInv(defGroup->aaBox) == WorldCull_notOutside) {
                continue;
            }

            if (interior ? (data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_BILLBOARDED) : (data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_STATIC)) {
                ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

                if (buffers.m_groupCount >= 0x800) {
                    break;
                }

                buffers.m_groupMatrices[buffers.m_groupCount] = &def->mat;
                buffers.m_groups[buffers.m_groupCount++] = def->mapObj->GetGroupLevel(group, defGroup->detailLevel);
            }

            for (CMapBaseObjLink* link = defGroup->doodadDefLinkList.Head(); link; link = defGroup->doodadDefLinkList.Next(link)) {
                CMapDoodadDef* doodad = static_cast<CMapDoodadDef*>(link->owner);

                if (doodad->shadowStamps[band] == CShadowQuery::s_stamp) {
                    continue;
                }

                doodad->shadowStamps[band] = CShadowQuery::s_stamp;
                CM2Model* model = doodad->model;

                if (!model || !(doodad->flags & MAPOBJ_FLAG_PREPARED) || CWorldScene::IsBeyondFadeDistance(doodad->sphere.c, doodad->fadeLevel) || maxDoodadSize < doodad->sphere.r) {
                    continue;
                }

                int32_t wanted = model->GetBillboardBoneCount() ? castDoodads : castOther;

                if (wanted && extents.Intersects(doodad->bbox) && data.m_bandFrustums[band].Cull(doodad->bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(doodad->bbox) != WorldCull_notOutside)) {
                    model->GatherModelBatchesShadowMap(CShadowQuery::s_bandBuffers[band].m_untextured, CShadowQuery::s_bandBuffers[band].m_textured);
                }
            }
        }
    }
}

void CShadowQuery::QueryMapObjDefs(CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand) {
    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.Next(def)) {
        CShadowQuery::QueryMapObjDef(def, data, firstBand, lastBand);
    }
}

void CShadowQuery::QueryMapObjDef(CMapObjDef* def, CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand) {
    if (def->flags & MAPOBJ_FLAG_DISABLED) {
        return;
    }

    CAaBox& lastExtents = data.m_extents[lastBand];

    if (!lastExtents.Intersects(def->bbox)) {
        return;
    }

    CFrustum& lastFrustum = data.m_bandFrustums[lastBand];

    if (!lastFrustum.Cull(def->bbox)) {
        return;
    }

    uint32_t groupCount = def->defGroups.m_count == 0xFFFFFFFF ? def->defGroups.m_dynamic.m_count : def->defGroups.m_count;

    for (uint32_t i = 0; i < groupCount; i++) {
        CMapObjDefGroup* defGroup = def->defGroups[i];
        CMapObjGroup* group = def->mapObj->GetGroup(i, 0);

        if (!group || !(group->flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK)) {
            continue;
        }

        if (!lastExtents.Intersects(defGroup->aaBox) || !lastFrustum.Cull(defGroup->aaBox)) {
            continue;
        }

        for (int32_t band = firstBand; band <= lastBand; band++) {
            if (data.m_extents[band].Intersects(defGroup->aaBox) && data.m_bandFrustums[band].Cull(defGroup->aaBox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(defGroup->aaBox) != WorldCull_notOutside)) {
                ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

                if (buffers.m_groupCount >= 0x800) {
                    break;
                }

                buffers.m_groupMatrices[buffers.m_groupCount] = &def->mat;
                buffers.m_groups[buffers.m_groupCount++] = def->mapObj->GetGroupLevel(group, defGroup->detailLevel);
                CShadowMaps::OnMovingCaster(band, defGroup->aaBox);
            }
        }

        for (CMapBaseObjLink* link = defGroup->doodadDefLinkList.Head(); link; link = defGroup->doodadDefLinkList.Next(link)) {
            CMapDoodadDef* doodad = static_cast<CMapDoodadDef*>(link->owner);

            if (!doodad->model || !(doodad->flags & MAPOBJ_FLAG_PREPARED)) {
                continue;
            }

            for (int32_t band = firstBand; band <= lastBand; band++) {
                if (doodad->shadowStamps[band] == CShadowQuery::s_stamp) {
                    continue;
                }

                doodad->shadowStamps[band] = CShadowQuery::s_stamp;

                if (!CWorldScene::IsBeyondFadeDistance(doodad->sphere.c, doodad->fadeLevel) && data.m_extents[band].Intersects(doodad->bbox) && data.m_bandFrustums[band].Cull(doodad->bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(doodad->bbox) != WorldCull_notOutside)) {
                    doodad->model->GatherModelBatchesShadowMap(CShadowQuery::s_bandBuffers[band].m_untextured, CShadowQuery::s_bandBuffers[band].m_textured);
                    CShadowMaps::OnMovingCaster(band, doodad->bbox);
                }
            }
        }
    }
}

void CShadowQuery::QueryTerrainBand(CShadowCacheQueryData& data, int32_t band) {
    float minSize;
    float maxSize;
    CShadowQuery::GetSize(data, band, &minSize, &maxSize);
    CAaBox& extents = data.m_extents[band];
    CiRect rect;
    rect.minY = 0;
    rect.minX = 0;
    rect.maxY = 0;
    rect.maxX = 0;
    GetChunkRect(extents, rect);

    for (int32_t row = rect.minY; row <= rect.maxY; row++) {
        for (int32_t col = rect.minX; col <= rect.maxX; col++) {
            CMapArea* area = CMap::GetAreaForChunk(col, row);

            if (!area || area->asyncObject) {
                continue;
            }

            CMapChunk* chunk = area->GetChunk(col, row);

            if (!chunk) {
                continue;
            }

            if (!extents.Intersects(chunk->bbox)) {
                continue;
            }

            if (!data.m_bandFrustums[band].Cull(chunk->bbox) || (data.m_useCullFrustum[band] && data.m_cullFrustums[band].CullInv(chunk->bbox) == WorldCull_notOutside)) {
                continue;
            }

            for (CMapBaseObjLink* link = chunk->doodadDefLinkList.Head(); link; link = chunk->doodadDefLinkList.Next(link)) {
                CMapDoodadDef* doodad = static_cast<CMapDoodadDef*>(link->owner);

                if (doodad->shadowStamps[band] == CShadowQuery::s_stamp) {
                    continue;
                }

                doodad->shadowStamps[band] = CShadowQuery::s_stamp;
                CM2Model* model = doodad->model;

                if (!model || !(doodad->flags & MAPOBJ_FLAG_PREPARED) || CWorldScene::IsBeyondFadeDistance(doodad->sphere.c, doodad->fadeLevel) || maxSize < doodad->sphere.r) {
                    continue;
                }

                int32_t wanted = model->GetBillboardBoneCount() ? (data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_BILLBOARDED) : (data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_STATIC);

                if (wanted && extents.Intersects(doodad->bbox) && data.m_bandFrustums[band].Cull(doodad->bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(doodad->bbox) != WorldCull_notOutside)) {
                    model->GatherModelBatchesShadowMap(CShadowQuery::s_bandBuffers[band].m_untextured, CShadowQuery::s_bandBuffers[band].m_textured);
                }
            }
        }
    }
}

void CShadowQuery::QueryTerrain(CShadowCacheQueryData& data, int32_t firstBand, int32_t lastBand) {
    CiRect rect;
    rect.minY = 0;
    rect.minX = 0;
    rect.maxY = 0;
    rect.maxX = 0;
    GetChunkRect(data.m_extents[data.m_lastBand], rect);

    for (int32_t row = rect.minY; row <= rect.maxY; row++) {
        for (int32_t col = rect.minX; col <= rect.maxX; col++) {
            CMapArea* area = CMap::GetAreaForChunk(col, row);

            if (!area || area->asyncObject) {
                continue;
            }

            CMapChunk* chunk = area->GetChunk(col, row);

            if (!chunk) {
                continue;
            }

            CAaBox& lastExtents = data.m_extents[lastBand];

            if (!lastExtents.Intersects(chunk->bbox)) {
                continue;
            }

            if (!data.m_bandFrustums[lastBand].Cull(chunk->bbox) || CWorldOcclusion::QueryVolumes(&chunk->sphere)) {
                continue;
            }

            for (CMapBaseObjLink* link = chunk->doodadDefLinkList.Head(); link; link = chunk->doodadDefLinkList.Next(link)) {
                CMapDoodadDef* doodad = static_cast<CMapDoodadDef*>(link->owner);
                CM2Model* model = doodad->model;

                if (!model || !(doodad->flags & MAPOBJ_FLAG_PREPARED)) {
                    continue;
                }

                uint32_t doodadFlag = model->GetBillboardBoneCount();

                for (int32_t band = firstBand; band <= lastBand; band++) {
                    if (doodad->shadowStamps[band] == CShadowQuery::s_stamp) {
                        continue;
                    }

                    doodad->shadowStamps[band] = CShadowQuery::s_stamp;

                    if (CWorldScene::IsBeyondFadeDistance(doodad->sphere.c, doodad->fadeLevel)) {
                        continue;
                    }

                    if (!(doodadFlag ? (data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_BILLBOARDED) : (data.m_queryFlags[band] & CShadowCacheQueryData::QUERY_STATIC))) {
                        continue;
                    }

                    if (data.m_extents[band].Intersects(doodad->bbox) && data.m_bandFrustums[band].Cull(doodad->bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(doodad->bbox) != WorldCull_notOutside)) {
                        model->GatherModelBatchesShadowMap(CShadowQuery::s_bandBuffers[band].m_untextured, CShadowQuery::s_bandBuffers[band].m_textured);
                    }
                }
            }
        }
    }
}
