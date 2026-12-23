#include "WoW/Source/WorldClient/ShadowMaps.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <vector>
#include "Engine/Source/Base/Profile.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Services/Texture.h"
#include "Engine/Source/ShaderEffect/CShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShadowCache.h"
#include "Engine/Source/Tempest/C3Vector.h"
#include "Engine/Source/Tempest/CAaBox.h"
#include "Engine/Source/Tempest/CFrustum.h"
#include "Engine/Source/Tempest/CiRect.h"
#include "WoW/Common/MapDefs.h"
#include "WoW/Source/WorldClient/CMap.h"
#include "WoW/Source/WorldClient/CMapArea.h"
#include "WoW/Source/WorldClient/CMapBaseObjLink.h"
#include "WoW/Source/WorldClient/CMapChunk.h"
#include "WoW/Source/WorldClient/CMapObj.h"
#include "WoW/Source/WorldClient/CWorldOcclusion.h"
#include "WoW/Source/WorldClient/MapDoodadDef.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/MapObjGroup.h"
#include "WoW/Source/WorldClient/ShadowQuery.h"
#include "WoW/Source/WorldClient/World.h"
#include "WoW/Source/WorldClient/WorldView.h"

// See ShadowMaps.h.

namespace {

/// The shadow map is cut in TILES x TILES squares, to restore only those a moving caster was drawn over.
const uint32_t TILES = 16;
/// Turning by this much moves the shadow of the top of a high tree by less than a texel of the finest map.
const float SUN_STEP = 0.0003f;
/// The light jumped rather than turned: every map has to follow at once.
const float SUN_JUMP = 0.01f;
/// Milliseconds between two gatherings of the casters of each map: thousands for the far ones.
const uint32_t s_checkMs[CShadowCache::NUM_MAPS] = { 100, 100, 500, 500 };
/// Milliseconds between two drawings of a map of the many far casters, that some enter or leave at each step of the camera.
const uint32_t FAR_MS = 1000;
/// The first of those maps.
const uint32_t FAR_MAP = 2;
/// The bands move by steps of this many yards, as the original's do.
const float s_steps[CShadowCache::NUM_MAPS] = { 0.0f, 2.0f, 4.0f, 16.0f };
/// The distance from the viewer to the camera is rounded up to a multiple of it.
const float ZOOM_STEP = 5.0f;
/// Going further than this between two frames is a jump, not a move.
const float JUMP = 10.0f;

/// Never set in the address of an object.
const uintptr_t FREED = 1;

struct ShadowMap {
    /// The static map holds what the members below say.
    bool valid = false;
    /// The shadow map holds the window x, y of it, but for the tiles of m_moving.
    bool copied = false;
    /// The middle of the static map, and the light it was drawn with.
    C3Vector anchor = C3Vector(0.0f, 0.0f, 0.0f);
    C3Vector sunDir = C3Vector(0.0f, 0.0f, 0.0f);
    /// The axes of the map in the world.
    C3Vector right = C3Vector(0.0f, 0.0f, 0.0f);
    C3Vector up = C3Vector(0.0f, 0.0f, 0.0f);
    float radius = 0.0f;
    float texel = 0.0f;
    /// From the middle of the static map to that of the window, in texels along right and up.
    int32_t x = 0;
    int32_t y = 0;
    /// The middle of the window.
    C3Vector center = C3Vector(0.0f, 0.0f, 0.0f);
    /// Of the casters the static map was drawn with.
    uint64_t signature = 0;
    /// When they were last gathered, and when they were found to be others.
    uint32_t checked = 0;
    uint32_t changed = 0;
    /// The tiles moving casters were drawn over, a bit each.
    uint16_t moving[TILES] = {};
    /// The addresses of the doodads around the static map that are drawn each frame, in order. FREED is set in those of
    /// the doodads freed since, which keeps the order.
    std::vector<uintptr_t> animated;
};

ShadowMap s_maps[CShadowCache::NUM_MAPS];
/// The map objects that move, wherever they are.
std::vector<CMapObjDef*> s_movingDefs;
/// The first of the maps the casters are gathered for, null while they are not drawn over a copy.
ShadowMap* s_gathering;
/// A doodad seen from no further than this is all in the map before the one gathered for, for each fade level.
bool s_covered[5];
/// The viewer and the camera on the last frame.
C3Vector s_lastPos = C3Vector(0.0f, 0.0f, 0.0f);
C3Vector s_lastView = C3Vector(0.0f, 0.0f, 0.0f);
uint32_t s_generation;
/// The interior map was cleared and nothing was drawn into it since.
bool s_interiorClear;

float Dot(const C3Vector& a, const C3Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

uint64_t Mix(uint64_t hash, uint64_t value) {
    hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
    return hash ^ (hash >> 32);
}

uint64_t Mix(uint64_t hash, const C44Matrix& matrix) {
    uint32_t position[3];
    memcpy(position, &matrix.d0, sizeof(position));
    hash = Mix(hash, position[0] | static_cast<uint64_t>(position[1]) << 32);
    return Mix(hash, position[2]);
}

CShadowBand& Band(uint32_t map) {
    return map ? CShadowCache::s_extShadowBands[map - 1] : CShadowCache::s_extDynShadow;
}

void SetAxes(ShadowMap& map, const C3Vector& up) {
    // Those of GxuXformCreateLookAtXXX.
    map.right = C3Vector::Cross(up, map.sunDir);
    map.right.Normalize();
    map.up = C3Vector::Cross(map.sunDir, map.right);
    map.up.Normalize();
}

/**
 * Puts the window of a map around a point, on the texels of its static map.
 *
 * @return the larger of its distances to the middle of the static map
 */
int32_t PlaceWindow(ShadowMap& map, const C3Vector& pos) {
    const C3Vector offset = pos - map.anchor;
    // Far away, the texels do not fit in an integer.
    const float limit = 1000000.0f;
    map.x = static_cast<int32_t>(floorf(std::clamp(Dot(offset, map.right) / map.texel, -limit, limit) + 0.5f));
    map.y = static_cast<int32_t>(floorf(std::clamp(Dot(offset, map.up) / map.texel, -limit, limit) + 0.5f));
    map.center = map.anchor + map.right * (map.x * map.texel) + map.up * (map.y * map.texel);
    return std::max(std::abs(map.x), std::abs(map.y));
}

/// The frustums and the matrix of a square around a point, seen from the light.
void SetFrustum(CShadowCacheQueryData& data, int32_t band, const C3Vector& pos, float radius, C3Vector& up) {
    data.m_pos[band] = pos;
    data.m_radius[band] = radius;
    data.m_bounds[band][0] = -radius;
    data.m_bounds[band][1] = radius;
    data.m_bounds[band][2] = -radius;
    data.m_bounds[band][3] = radius;
    data.m_texBounds[band][0] = 0.0f;
    data.m_texBounds[band][1] = 1.0f;
    data.m_texBounds[band][2] = 0.0f;
    data.m_texBounds[band][3] = 1.0f;
    CShadowQuery::FrustumCallback(data.m_frustums[band], data.m_matrices[band], up, data, band);
    data.m_frustums[band].Extents(data.m_extents[band]);
}

/// The textures of the casters gathered: without its texture, a caster is not drawn.
uint64_t LoadedTextures(const CModelBatchList& textured, uint32_t first) {
    uint64_t loaded = 0;

    for (uint32_t i = first; i < textured.m_count; i++) {
        CM2Model* model = textured.m_batches[i].m_model;
        const uint32_t index = textured.m_batches[i].m_batchIndex;
        const M2Batch* batch = model->m_optGeo ? &model->m_optGeo->m_batches[index] : &model->m_shared->m_skinData->batches[index];
        const M2Data* data = model->m_shared->m_data;
        const uint16_t texture = data->textureCombos[batch->m_textureComboIndex];
        loaded += texture < data->textures.count && model->m_textures[texture] && TextureGetGxTex(model->m_textures[texture], 0, nullptr);
    }

    return loaded;
}

/**
 * Gathers a doodad around a static map: its shadow with the still casters, or the doodad with those drawn each frame.
 *
 * @return what it adds to the signature
 */
uint64_t GatherDoodad(CMapDoodadDef* doodad, ShadowMap& map, CShadowCacheQueryData& data) {
    // Stands for "visited by this gathering", since a doodad is linked to each place it touches.
    if (doodad->queryTag == static_cast<int32_t>(CMap::s_queryTag)) {
        return 0;
    }

    doodad->queryTag = static_cast<int32_t>(CMap::s_queryTag);
    CM2Model* model = doodad->model;

    if (!model || !(doodad->flags & MAPOBJ_FLAG_PREPARED) || !data.m_extents[0].Intersects(doodad->bbox) || !data.m_bandFrustums[0].Cull(doodad->bbox)) {
        return 0;
    }

    if (doodad->fadeLevel < std::size(s_covered) && s_covered[doodad->fadeLevel]) {
        return 0;
    }

    // One of the game's objects moves when the server says so.
    const CM2Model::SHADOW_CASTER caster = model->PrepareShadowCaster();

    if (caster == CM2Model::SHADOW_CASTER_ANIMATED || (caster == CM2Model::SHADOW_CASTER_STILL && (doodad->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_EXTERNAL))) {
        map.animated.push_back(reinterpret_cast<uintptr_t>(doodad));
        return 0;
    }

    if (caster == CM2Model::SHADOW_CASTER_NOT_LOADED || CWorldScene::IsBeyondFadeDistance(doodad->sphere.c, doodad->fadeLevel)) {
        return 0;
    }

    ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];
    const uint32_t untextured = buffers.m_untextured.m_count;
    const uint32_t textured = buffers.m_textured.m_count;
    model->GatherModelBatchesShadowMap(buffers.m_untextured, buffers.m_textured);
    uint64_t hash = Mix(reinterpret_cast<uintptr_t>(model), buffers.m_untextured.m_count - untextured);
    hash = Mix(hash, (buffers.m_textured.m_count - textured) | LoadedTextures(buffers.m_textured, textured) << 32);
    return Mix(hash, model->m_worldTransform);
}

uint64_t GroupSignature(const CMapObjDef* def, CMapObjGroup* group) {
    uint64_t hash = Mix(reinterpret_cast<uintptr_t>(group), group->batchListCount);
    hash = Mix(hash, def->mat);

    if (group->runtimeFlags & CMapObjGroup::RUNTIME_FLAGS::ALL_BATCHES_OPAQUE) {
        return hash;
    }

    uint32_t loaded = 0;

    for (int32_t i = 0; i < group->batchListCount; i++) {
        SMOMaterial& material = group->parent->materialList[group->batchList[i].texture];
        loaded += TextureGetGxTex(material.Textures()[SMOMaterial::MAPID_DIFFUSE], 0, nullptr) != nullptr;
    }

    return Mix(hash, loaded);
}

/// CShadowQuery::QueryMapObjDefs for the still map objects and all that is in them.
uint64_t GatherMapObjDefs(ShadowMap& map, CShadowCacheQueryData& data) {
    ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];
    CAaBox& extents = data.m_extents[0];
    CFrustum& frustum = data.m_bandFrustums[0];
    uint64_t signature = 0;
    s_movingDefs.clear();

    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.Next(def)) {
        if (def->flags & MAPOBJ_FLAG_DISABLED) {
            continue;
        }

        const bool moving = def->flags & MAPOBJ_FLAG_NO_DEPTH_SORT;

        if (moving) {
            s_movingDefs.push_back(def);
        } else if (!extents.Intersects(def->bbox) || !frustum.Cull(def->bbox)) {
            continue;
        }

        const uint32_t groupCount = def->defGroups.m_count == 0xFFFFFFFF ? def->defGroups.m_dynamic.m_count : def->defGroups.m_count;

        for (uint32_t i = 0; i < groupCount; i++) {
            CMapObjDefGroup* defGroup = def->defGroups[i];

            if (moving) {
                // Its doodads go with it, wherever else they are linked.
                for (CMapBaseObjLink* link = defGroup->doodadDefLinkList.Head(); link; link = defGroup->doodadDefLinkList.Next(link)) {
                    static_cast<CMapDoodadDef*>(link->owner)->queryTag = static_cast<int32_t>(CMap::s_queryTag);
                }

                continue;
            }

            CMapObjGroup* group = def->mapObj->GetGroup(i, 0);

            if (!group || !(group->flags & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR_CLASSIFICATION_MASK) || !extents.Intersects(defGroup->aaBox) || !frustum.Cull(defGroup->aaBox)) {
                continue;
            }

            if (buffers.m_groupCount < 0x800) {
                buffers.m_groupMatrices[buffers.m_groupCount] = &def->mat;
                buffers.m_groups[buffers.m_groupCount++] = group;
                signature += GroupSignature(def, group);
            }

            for (CMapBaseObjLink* link = defGroup->doodadDefLinkList.Head(); link; link = defGroup->doodadDefLinkList.Next(link)) {
                signature += GatherDoodad(static_cast<CMapDoodadDef*>(link->owner), map, data);
            }
        }
    }

    return signature;
}

/// CShadowQuery::QueryTerrain for a static map.
uint64_t GatherTerrain(ShadowMap& map, CShadowCacheQueryData& data) {
    CiRect rect;
    CShadowQuery::GetChunkRect(data.m_extents[0], rect);
    uint64_t signature = 0;

    for (int32_t row = rect.minY; row <= rect.maxY; row++) {
        for (int32_t col = rect.minX; col <= rect.maxX; col++) {
            CMapArea* area = CMap::GetAreaForChunk(col, row);

            if (!area || area->asyncObject) {
                continue;
            }

            CMapChunk* chunk = area->GetChunk(col, row);

            if (!chunk || !data.m_extents[0].Intersects(chunk->bbox) || !data.m_bandFrustums[0].Cull(chunk->bbox) || CWorldOcclusion::QueryVolumes(&chunk->sphere)) {
                continue;
            }

            for (CMapBaseObjLink* link = chunk->doodadDefLinkList.Head(); link; link = chunk->doodadDefLinkList.Next(link)) {
                signature += GatherDoodad(static_cast<CMapDoodadDef*>(link->owner), map, data);
            }
        }
    }

    return signature;
}

/**
 * Gathers the casters of a static map: the still ones in the buffers of the first band, the doodads to draw each frame
 * in the map's list, and the map objects that move in s_movingDefs.
 *
 * @param farthest  the middle of the last band, whose near plane stands for the light when it looks behind the hills
 * @return a signature of the still ones, which changes when the static map has to be drawn again
 */
uint64_t GatherStatic(uint32_t index, CShadowCacheQueryData& data, const C3Vector& farthest) {
    PROFILE_ZONE_N("Static shadow casters");
    ShadowMap& map = s_maps[index];
    CShadowBand& last = CShadowCache::s_extShadowBands[2];
    CShadowCache::s_sunDir = map.sunDir;
    CWorldOcclusion::ClearVolumes();

    if (index) {
        CShadowCacheQueryData view;
        view.m_queryFlags[0] = CShadowCacheQueryData::QUERY_STATIC;
        SetFrustum(view, 0, farthest, last.m_radius, last.m_dir);
        const C3Vector* corners = view.m_frustums[0].corners;
        const C3Vector eye = (corners[0] + corners[1] + corners[2] + corners[3]) * 0.25f;
        CWorldScene::CreateOcclusionVolumes(&eye, corners, 1);
    }

    // With these flags alone, the frustum is not cut to what the camera sees: the static map outlives the view.
    data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_STATIC;
    SetFrustum(data, 0, map.anchor, map.radius + CShadowCache::s_staticMargin * map.texel, Band(index).m_dir);
    data.m_lastBand = 0;

    // Small doodads are only drawn near the camera, where the map before this one is read. By steps, for the signature
    // not to change with the camera.
    const float zoom = ceilf((CWorldScene::s_activeWorldView - s_lastPos).Mag() / ZOOM_STEP) * ZOOM_STEP;

    for (uint32_t level = 0; level < std::size(s_covered); level++) {
        // The largest of the level, and the step the middle of the map before is rounded to on each axis.
        const float reach = CWorldScene::s_fadeDistMin[level] + zoom + CWorldView::s_fadeSize[level] + 2.0f * s_steps[index ? index - 1 : 0];
        s_covered[level] = index && level < 4 && reach < Band(index - 1).m_radius;
    }

    CShadowQuery::AllocBuffers();
    CMap::s_queryTag++;
    map.animated.clear();
    uint64_t signature = GatherMapObjDefs(map, data);
    signature += GatherTerrain(map, data);
    std::sort(map.animated.begin(), map.animated.end());
    return signature;
}

void DrawStatic(uint32_t index, CShadowCacheQueryData& data) {
    PROFILE_ZONE_N("Static shadow map");
    CGxTex* color = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);
    CGxTex* depth = TextureGetGxTex(CShadowCache::s_staticShadows[index], 1, nullptr);
    CShadowCache::s_sunDir = s_maps[index].sunDir;
    CShadowQuery::RenderCallback(data, 0, color, depth, Band(index).m_dir);
    s_maps[index].copied = false;
}

/// Draws a static map around a point.
void Redraw(uint32_t index, const C3Vector& pos, const C3Vector& sunDir, const C3Vector& farthest) {
    ShadowMap& map = s_maps[index];
    CShadowBand& band = Band(index);
    const bool sameSun = map.valid && map.sunDir == sunDir;
    // On the texels of the map before it, for the edges of the shadows to stay where they are.
    map.anchor = map.center + sunDir * Dot(pos - map.center, sunDir);
    map.sunDir = sunDir;
    map.radius = band.m_radius;
    map.texel = 2.0f * band.m_radius / static_cast<float>(CShadowCache::s_shadowSize);
    SetAxes(map, band.m_dir);

    if (!sameSun || PlaceWindow(map, pos) > 1) {
        map.anchor = pos;
        PlaceWindow(map, pos);
    }

    CShadowCacheQueryData data;
    map.signature = GatherStatic(index, data, farthest);
    map.checked = World::s_m2Scene->m_time;
    map.changed = map.checked;
    DrawStatic(index, data);
    map.valid = true;
}

/// Copies the window of the static map to the shadow map: all of it, or the tiles with what moved on the last frame.
void RestoreWindow(uint32_t index) {
    ShadowMap& map = s_maps[index];
    const uint32_t size = CShadowCache::s_shadowSize;
    const uint32_t tile = size / TILES;
    const int32_t left = static_cast<int32_t>(CShadowCache::s_staticMargin) + map.x;
    const int32_t top = static_cast<int32_t>(CShadowCache::s_staticMargin) - map.y;
    CGxDevice::DepthCopy copies[TILES * TILES / 2];
    uint32_t count = 0;

    if (!map.copied) {
        copies[count++] = { left, top, 0, 0, size, size };
    } else {
        for (uint32_t row = 0; row < TILES;) {
            const uint16_t tiles = map.moving[row];
            const uint32_t first = row++;

            while (row < TILES && map.moving[row] == tiles) {
                row++;
            }

            for (uint32_t col = 0; col < TILES;) {
                if (!(tiles >> col & 1)) {
                    col++;
                    continue;
                }

                const uint32_t start = col;

                while (col < TILES && tiles >> col & 1) {
                    col++;
                }

                const int32_t x = static_cast<int32_t>(start * tile);
                const int32_t y = static_cast<int32_t>(first * tile);
                copies[count++] = { left + x, top + y, x, y, (col - start) * tile, (row - first) * tile };
            }
        }
    }

    memset(map.moving, 0, sizeof(map.moving));

    if (!count) {
        return;
    }

    CShadowBand& band = Band(index);
    CGxTex* depth = TextureGetGxTex(band.m_textures[index ? 0 : 1], 1, nullptr);
    // The last map drawn is still the target.
    GxRenderTargetSet(GxBuffers_Depth, nullptr, 0);
    g_theGxDevicePtr->DeviceCopyDepth(TextureGetGxTex(CShadowCache::s_staticShadows[index], 1, nullptr), depth, copies, count);
    map.copied = true;
}

/// Draws what moves over the windows of some maps, the first of which is `first`.
void DrawMoving(CShadowCacheQueryData& data, uint32_t first) {
    CShadowQuery::AllocBuffers();

    if (!++CShadowQuery::s_stamp) {
        CShadowQuery::s_stamp = 1;
    }

    // The tiles of the last frame are restored before those of this one are known.
    for (int32_t band = 0; band <= data.m_lastBand; band++) {
        RestoreWindow(first + band);
    }

    {
        PROFILE_ZONE_N("Moving shadow casters");
        s_gathering = &s_maps[first];
        CShadowQuery::GatherShadowCasters(data, 0, data.m_lastBand);

        for (CMapObjDef* def : s_movingDefs) {
            CShadowQuery::QueryMapObjDef(def, data, 0, data.m_lastBand);
        }

        for (int32_t band = 0; band <= data.m_lastBand; band++) {
            ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

            for (const uintptr_t address : s_maps[first + band].animated) {
                CMapDoodadDef* doodad = reinterpret_cast<CMapDoodadDef*>(address);

                if (address & FREED || !doodad->model || !(doodad->flags & MAPOBJ_FLAG_PREPARED) || CWorldScene::IsBeyondFadeDistance(doodad->sphere.c, doodad->fadeLevel)) {
                    continue;
                }

                if (data.m_extents[band].Intersects(doodad->bbox) && data.m_bandFrustums[band].Cull(doodad->bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(doodad->bbox) != WorldCull_notOutside)) {
                    doodad->model->GatherModelBatchesShadowMap(buffers.m_untextured, buffers.m_textured);
                    CShadowMaps::OnMovingCaster(band, doodad->bbox);
                }
            }
        }

        s_gathering = nullptr;
    }

    CGxTex* color = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);

    for (int32_t band = 0; band <= data.m_lastBand; band++) {
        const ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

        if (buffers.m_groupCount || buffers.m_untextured.m_count || buffers.m_textured.m_count) {
            CShadowCache::s_sunDir = s_maps[first + band].sunDir;
            CShadowBand& target = Band(first + band);
            CShadowQuery::RenderCasters(data, band, color, TextureGetGxTex(target.m_textures[first + band ? 0 : 1], 1, nullptr), target.m_dir, false);
        }
    }
}

/// The map of the units inside buildings, read with the matrix of the detail map.
void DrawInterior(const C3Vector& pos) {
    CShadowBand& band = CShadowCache::s_extDynShadow;
    CShadowCacheQueryData data;
    SetFrustum(data, 0, pos, band.m_radius, band.m_dir);
    CShadowCache::s_extDynShadowCullRect = data.m_cullRects[0];
    data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_INTERIOR;
    data.m_lastBand = 0;
    CShadowQuery::AllocBuffers();
    CShadowQuery::GatherShadowCasters(data, 0, 0);
    const ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];
    const bool empty = !buffers.m_untextured.m_count && !buffers.m_textured.m_count;

    if (!empty || !s_interiorClear) {
        CShadowQuery::RenderCallback(data, 0, TextureGetGxTex(band.m_textures[0], 1, nullptr), TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr), band.m_dir);
        s_interiorClear = empty;
    }
}

/**
 * Draws the static maps that have to be, one a frame when it can wait.
 *
 * @param still  the camera has not moved since the last frame
 */
void UpdateStatic(const C3Vector (&positions)[CShadowCache::NUM_MAPS], const C3Vector& sunDir, bool still) {
    const int32_t margin = static_cast<int32_t>(CShadowCache::s_staticMargin);
    const C3Vector& farthest = positions[CShadowCache::NUM_MAPS - 1];
    bool late[CShadowCache::NUM_MAPS];
    bool drawn = false;

    for (uint32_t i = 0; i < CShadowCache::NUM_MAPS; i++) {
        ShadowMap& map = s_maps[i];
        const int32_t x = map.x;
        const int32_t y = map.y;
        const int32_t distance = map.valid ? PlaceWindow(map, positions[i]) : 0;
        const C3Vector turn = sunDir - map.sunDir;
        const float turned = Dot(turn, turn);
        map.copied &= map.x == x && map.y == y;
        late[i] = distance > margin * 3 / 4 || turned > SUN_STEP * SUN_STEP;

        if (!map.valid || distance > margin || turned > SUN_JUMP * SUN_JUMP) {
            Redraw(i, positions[i], sunDir, farthest);
            late[i] = false;
            drawn = true;
        }
    }

    for (uint32_t i = 0; i < CShadowCache::NUM_MAPS && !drawn; i++) {
        if (late[i]) {
            Redraw(i, positions[i], sunDir, farthest);
            drawn = true;
        }
    }

    if (drawn) {
        return;
    }

    // One a frame, the one that has waited the longest past its turn.
    const uint32_t time = World::s_m2Scene->m_time;
    uint32_t index = CShadowCache::NUM_MAPS;
    uint32_t longest = 0;

    for (uint32_t i = 0; i < CShadowCache::NUM_MAPS; i++) {
        const uint32_t waited = time - s_maps[i].checked;

        if (waited >= s_checkMs[i] && waited - s_checkMs[i] >= longest) {
            longest = waited - s_checkMs[i];
            index = i;
        }
    }

    if (index == CShadowCache::NUM_MAPS) {
        return;
    }

    ShadowMap& map = s_maps[index];
    map.checked = time;
    CShadowCacheQueryData data;
    const uint64_t signature = GatherStatic(index, data, farthest);

    if (signature != map.signature && (index < FAR_MAP || still || time - map.changed >= FAR_MS)) {
        map.signature = signature;
        map.changed = time;
        DrawStatic(index, data);
    }

    // A model may reach out of its box, where nothing restores the map.
    map.copied = false;
}

} // namespace

void CShadowMaps::Update(const C3Vector& pos, BOOL useCullFrustum) {
    const C3Vector sunDir = CShadowCache::s_sunDir;
    C3Vector positions[CShadowCache::NUM_MAPS] = { pos, pos, pos, pos };

    const bool still = CWorldScene::s_activeWorldView == s_lastView;
    const bool jump = (pos - s_lastPos).SquaredMag() > JUMP * JUMP;
    s_lastView = CWorldScene::s_activeWorldView;
    s_lastPos = pos;

    if (jump || s_generation != CShadowCache::s_generation) {
        s_generation = CShadowCache::s_generation;
        s_interiorClear = false;

        for (ShadowMap& map : s_maps) {
            map.valid = false;
        }
    }

    CShadowCache::s_extDynShadow.m_dir = C3Vector(1.0f, 0.0f, 0.0f);

    if (!useCullFrustum) {
        // Nothing of the exterior is seen: its maps stay as they are.
        CShadowCache::s_extDynShadow.m_lastPos = pos;
        CShadowCache::s_extDynShadow.m_sunDir = sunDir;
        DrawInterior(pos);
        CShadowCache::s_sunDir = sunDir;
        return;
    }

    for (uint32_t i = 1; i < CShadowCache::NUM_MAPS; i++) {
        positions[i].x = floorf(pos.x / s_steps[i]) * s_steps[i];
        positions[i].y = floorf(pos.y / s_steps[i]) * s_steps[i];
        positions[i].z = floorf(pos.z / s_steps[i]) * s_steps[i];
    }

    UpdateStatic(positions, sunDir, still);

    for (uint32_t i = 0; i < CShadowCache::NUM_MAPS; i++) {
        CShadowBand& band = Band(i);
        band.m_lastPos = s_maps[i].center;
        band.m_pos = s_maps[i].center;
        band.m_sunDir = s_maps[i].sunDir;
    }

    CShadowCache::s_sunDir = s_maps[0].sunDir;
    DrawInterior(s_maps[0].center);

    const int32_t flags = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_WORLD_MASK;
    CShadowCacheQueryData detail;
    SetFrustum(detail, 0, s_maps[0].center, s_maps[0].radius, CShadowCache::s_extDynShadow.m_dir);
    detail.m_queryFlags[0] = flags;
    detail.m_lastBand = 0;
    DrawMoving(detail, 0);

    CShadowCacheQueryData bands;
    CFrustum inner = detail.m_frustums[0];

    for (int32_t i = 0; i < 3; i++) {
        const ShadowMap& map = s_maps[i + 1];
        CShadowCache::s_sunDir = map.sunDir;
        SetFrustum(bands, i, map.center, map.radius, CShadowCache::s_extShadowBands[i].m_dir);
        bands.m_queryFlags[i] = flags;
        // What is all in the map before it casts no shadow out of it.
        inner.InvertPlanes();
        bands.m_cullFrustums[i] = inner;
        bands.m_useCullFrustum[i] = 1;
        inner = bands.m_frustums[i];
    }

    bands.m_lastBand = 2;
    DrawMoving(bands, 1);

    // CShadowQuery::RenderCallback does it for the frames that draw a map.
    CShaderEffect::s_shadowValue = CShadowCache::GetShadowValue();
    CShadowCache::s_sunDir = sunDir;
}

void CShadowMaps::OnMovingCaster(int32_t band, const CAaBox& box) {
    if (!s_gathering) {
        return;
    }

    ShadowMap& map = s_gathering[band];
    const C3Vector center = (box.b + box.t) * 0.5f;
    // An animation may reach out of the box.
    const C3Vector half = (box.t - box.b) * 0.75f;
    const C3Vector offset = center - map.center;
    const float x = Dot(offset, map.right);
    const float y = Dot(offset, map.up);
    const float width = fabsf(map.right.x) * half.x + fabsf(map.right.y) * half.y + fabsf(map.right.z) * half.z;
    const float height = fabsf(map.up.x) * half.x + fabsf(map.up.y) * half.y + fabsf(map.up.z) * half.z;
    const float scale = TILES / (2.0f * map.radius);
    const float last = TILES - 1.0f;
    const int32_t left = static_cast<int32_t>(std::clamp((x - width + map.radius) * scale, 0.0f, last));
    const int32_t right = static_cast<int32_t>(std::clamp((x + width + map.radius) * scale, 0.0f, last));
    const int32_t top = static_cast<int32_t>(std::clamp((map.radius - y - height) * scale, 0.0f, last));
    const int32_t bottom = static_cast<int32_t>(std::clamp((map.radius - y + height) * scale, 0.0f, last));
    const uint16_t tiles = static_cast<uint16_t>((2u << right) - (1u << left));

    for (int32_t row = top; row <= bottom; row++) {
        map.moving[row] |= tiles;
    }
}

void CShadowMaps::OnDoodadDefFree(CMapDoodadDef* doodadDef) {
    const uintptr_t address = reinterpret_cast<uintptr_t>(doodadDef);

    for (ShadowMap& map : s_maps) {
        const auto doodad = std::lower_bound(map.animated.begin(), map.animated.end(), address);

        if (doodad != map.animated.end() && *doodad == address) {
            *doodad |= FREED;
        }
    }
}

void CShadowMaps::OnMapObjDefFree(CMapObjDef* mapObjDef) {
    auto def = std::find(s_movingDefs.begin(), s_movingDefs.end(), mapObjDef);

    if (def != s_movingDefs.end()) {
        s_movingDefs.erase(def);
    }
}

void CShadowMaps::OnMapObjDefMove(CMapObjDef* mapObjDef) {
    if (mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT) {
        return;
    }

    // From now on it is drawn each frame: the static maps lose it at once.
    for (ShadowMap& map : s_maps) {
        map.valid = false;
    }
}
