#include "game/world/buildings/BuildingData.h"
#include "game/world/map/MapEntity.h"
#include "game/world/lighting/WorldLightingConstants.h"
#include "engine/math/geometry/C3Segment.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/WMOAreaTableRec.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/map/CMap.h"
#include "game/world/World.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/time/FrameTime.h"
#include <cmath>
#include <cstring>
#include <typeinfo>
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/World.h"
#include "game/world/map/MapDefs.h"
#include <cfloat>
#include <cstdlib>
#include <new>
#include <algorithm>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/streaming/Streaming.h"
#include "engine/base/Handle.h"
#include "engine/base/RCString.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/CGxMatrixStack.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPC.h"
#include "engine/math/geometry/CWFrustum.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/Types.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/graphics/util/GxuScene.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/geometry/CBoundingBox.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/geometry/CiRect.h"
#include "game/world/queries/AaBsp.h"
#include "game/app/Client.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/data/records/MapRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/app/LoadingScreen.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/camera/Camera.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/Barrier.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/buildings/CPortalView.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/buildings/ClipInfo.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/liquid/LiquidEnvironment.h"
#include "game/world/liquid/LiquidGeomFactories.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/map/MapEntity.h"
#include "game/world/map/MapLoad.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/liquid/Particulate.h"
#include "game/world/shadows/ShadowQuery.h"
#include "game/world/visibility/SortTable.h"
#include "game/world/map/Types.h"
#include "game/world/WorldParam.h"
#include "game/world/visibility/WorldView.h"
#include "game/world/Zones.h"
#include <malloc.h>
#include <cstdio>
#include "engine/console/IConsole.h"
#include "engine/math/CImVector.h"

static const float dirLightScaleRate = 3.3333333f;

float CMapStaticEntity::s_characterAmbient = 1.0f;

C3Vector CMapStaticEntity::s_interiorSunDir = C3Vector(-0.30822f, -0.30822f, -0.9f);

int32_t s_entityCanLink = 1;

static const float dirLightScaleAmount = 0.5f;



CMapStaticEntity::CMapStaticEntity() {
    this->sphere.c = C3Vector(0.0f, 0.0f, 0.0f);
    this->sphere.r = 0.0f;
    this->scale = 0.0f;
    this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_CONSTRUCTOR_CLEAR_MASK;
    this->distanceToCamera = 0.0f;
    this->liquidHeight = 0.0f;
    this->model = nullptr;
    this->diffuseLightScale = 0.0f;
    this->queryTag = 0;
    this->shadowStamps[0] = 0;
    this->shadowStamps[1] = 0;
    this->shadowStamps[2] = 0;
    this->unused_002B = 0;
    this->fadeLevel = 0;
    this->visCenter = C3Vector(0.0f, 0.0f, 0.0f);
    this->culled = CULL_UNTESTED;
}

void SMOFog::Fogs::Blend(const Fogs& fogs, float t) {
    for (int32_t i = 0; i < NUM_FOGS; i++) {
        this->fog[i].end = (fogs.fog[i].end - this->fog[i].end) * t + this->fog[i].end;
        this->fog[i].startScalar = t * (fogs.fog[i].startScalar - this->fog[i].startScalar) + this->fog[i].startScalar;
        this->fog[i].color = DayNight::InterpColor(this->fog[i].color, fogs.fog[i].color, t);
    }
}

FogQueue::FogQueue(const uint32_t* params) : CPriorityQ<FogQ, FogQ>(params) {
}

void FogQueue::Push(float distance, uint32_t fogIndex) {
    this->Grow();
    uint32_t index = this->Used() - 1;

    if (this->Used() != 1 && index != 1) {
        uint32_t parent;

        do {
            parent = index >> 1;

            if (distance < (*this)[parent].dist) {
                break;
            }

            (*this)[index] = (*this)[parent];
            index >>= 1;
        } while (parent > 1);
    }
    (*this)[index].dist = distance;
    (*this)[index].subscript = fogIndex;
}

CMapEntity::CMapEntity() {
    this->unused_00A8 = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_func = nullptr;
    this->funcParam = nullptr;
    this->funcParam64 = 0;
    this->funcParam32 = 0;
    this->frameSlot = 0;
    this->groundType = 0;
    this->liquidType = 0;
    this->unused_00BE = 0;
    this->splitBodyBone = 0xFFFFFFFF;
    this->targetAmbientColor.b = 0xFF;
    this->targetAmbientColor.g = 0x00;
    this->targetAmbientColor.r = 0x00;
    this->targetAmbientColor.a = 0x00;
    this->targetDiffuseLightScale = 0.0f;
    this->AddType(CMapBaseObj::Type_Entity);
}

/// The fog of a building is whole this far from its ways out, in yards of the world.
static constexpr float FOG_WHOLE_AT = 25.0f;

int32_t CMapEntity::QueryCameraFog(SMOFog* fog, CMapObjDef** mapObjDef, uint8_t* found, TSGrowableArray<uint32_t>** groups, float* distance) {
    if (!CWorldScene::s_viewerMapObjDef) {
        return 0;
    }

    CMapObj* owner = CWorldScene::s_viewerMapObjDef->mapObj;

    if (!owner || owner->FogCount() <= 1) {
        return 0;
    }

    C3Vector localPos = CWorldScene::s_activeWorldView * CWorldScene::s_viewerMapObjDef->invMat;
    // Distances are measured in the building: at another size they are that many times longer in the world.
    const float scale = CWorldMath::UniformScale(CWorldScene::s_viewerMapObjDef->mat);
    *found = 0;

    for (uint32_t i = 0; i < CWorldScene::s_viewerMapObjGroups.m_count; i++) {
        CMapObjGroup* group = owner->GetGroup(CWorldScene::s_viewerMapObjGroups.m_data[i], 0);

        if (group && !(group->flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK)) {
            *found = 1;
            float portalDistance = owner->DistFromClosestExtPortal(group, localPos, 1, FOG_WHOLE_AT / scale) * scale;

            if (portalDistance < *distance) {
                *distance = portalDistance;
            }
        }
    }

    if (*found) {
        *mapObjDef = CWorldScene::s_viewerMapObjDef;
        *groups = &CWorldScene::s_viewerMapObjGroups;
    } else {
        *distance = 0.0f;
    }

    *fog = owner->GetFog(0);

    uint32_t params[2] = { 32, 32 };
    static FogQueue s_fogQueue(params);

    CMapObjGroup* group = owner->GetGroup(CWorldScene::s_viewerMapObjGroups.m_data[0], 0);

    if (group) {
        for (uint32_t i = 0; i < 4; i++) {
            uint8_t fogIndex = group->fogs[i];

            if (!fogIndex) {
                continue;
            }

            const SMOFog& groupFog = owner->GetFog(fogIndex);
            float dx = groupFog.pos.x - localPos.x;
            float dy = groupFog.pos.y - localPos.y;
            float dz = groupFog.pos.z - localPos.z;
            float fogDistance = CMath::sqrt_(dx * dx + dy * dy + dz * dz);

            if (fogDistance < groupFog.end && !(groupFog.flags & SMOFog::F_IEBLEND)) {
                s_fogQueue.Push(fogDistance, fogIndex);
            }
        }
    }

    while (!s_fogQueue.Empty()) {
        FogQ entry = s_fogQueue.Pop();
        const SMOFog& groupFog = owner->GetFog(entry.subscript);
        float clamped = entry.dist;

        if (clamped < 0.0f) {
            clamped = 0.0f;
        } else if (groupFog.end <= clamped) {
            clamped = groupFog.end;
        }

        float weight;

        if (clamped >= groupFog.start) {
            weight = 1.0f - (clamped - groupFog.start) / (groupFog.end - groupFog.start);
        } else {
            weight = 1.0f;
        }

        fog->fogs.Blend(groupFog.fogs, weight);

        if (s_fogQueue.Used() == 1) {
            fog->flags = groupFog.flags;
        }
    }

    return 1;
}

void CMap::UpdateEntity(CMapEntity* entity) {
    STORM_ASSERT(s_entityCanLink);
    STORM_ASSERT(entity);
    entity->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_UPDATE_CLEAR_MASK;
    entity->flags = static_cast<MapObjFlag>((entity->flags & ~(MAPOBJ_FLAG_UNPLACED | MAPOBJ_FLAG_INTERIOR | MAPOBJ_FLAG_EXTERIOR)) | MAPOBJ_FLAG_UNPLACED);
    CMap::LinkStaticEntity(entity);

    if (entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE) {
        entity->UpdateMapObjLiquid();
    } else {
        int32_t lqWhich;
        int32_t unknown4;

        if (CMap::QueryLiquidStatus(&entity->position, &lqWhich, &entity->liquidHeight, &unknown4, 1)) {
            entity->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_IN_LIQUID;

            if (entity->liquidHeight <= entity->bbox.t.z) {
                entity->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
            } else {
                entity->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
            }

            STORM_ASSERT(static_cast<uint32_t>(lqWhich) < 65536);
            entity->liquidType = static_cast<uint16_t>(lqWhich);
        }
    }

    if (!(entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LINK_MULTIPLE_WMO_GROUPS) && (entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP) && entity->liquidHeight + 0.01f > entity->position.z) {
        uint32_t areaId;

        if (CMap::QueryAreaId(entity, areaId)) {
            const LiquidTypeRec* liquid = GetLiquidTypeRecForArea(areaId, entity->liquidType);

            if (liquid && ((liquid->m_flags & LIQUID_TYPE_FLAG_WATER_WALKING) || entity->liquidHeight > entity->position.z)) {
                entity->staticFlags = (entity->staticFlags & ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_RIPPLES) | ((liquid->m_flags & LIQUID_TYPE_FLAG_RIPPLE) ? MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_RIPPLES : 0u);
                entity->staticFlags = (entity->staticFlags & ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SPLASHES) | ((liquid->m_flags & LIQUID_TYPE_FLAG_SPLASH) ? MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SPLASHES : 0u);
            }
        }
    }

    if (entity->flags & MAPOBJ_FLAG_INTERIOR) {
        if (entity->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT) {
            entity->targetDiffuseLightScale = (2.5f - 1.0f) * (entity->m2DiffuseColor.a * ONE_OVER_255) + 1.0f;
        } else {
            entity->targetDiffuseLightScale = 1.0f;
        }

        return;
    }

    C3Vector ambient = CMap::s_mapLight->light.m_ambColor;
    float b = ambient.z > 0.0f ? (ambient.z < 1.0f ? ambient.z * 255.0f + 0.5f : 255.0f) : 0.0f;
    float g = ambient.y > 0.0f ? (ambient.y < 1.0f ? ambient.y * 255.0f + 0.5f : 255.0f) : 0.0f;
    float r = ambient.x > 0.0f ? (ambient.x < 1.0f ? 255.0f * ambient.x + 0.5f : 255.0f) : 0.0f;
    CImVector color;
    color.a = 0xFF;
    color.b = static_cast<uint8_t>(static_cast<int32_t>(b));
    color.g = static_cast<uint8_t>(static_cast<int32_t>(g));
    color.r = static_cast<uint8_t>(static_cast<int32_t>(r));
    entity->targetAmbientColor = color;

    if (CShadowCache::GetShadowMode() > 1 || (entity->flags & MAPOBJ_FLAG_IN_MAPOBJ) || !CMap::QueryShadow(&entity->position)) {
        entity->targetDiffuseLightScale = 2.5f;
    } else {
        entity->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_SHADOWED;
        entity->targetDiffuseLightScale = dirLightScaleAmount;
    }
}

void CMapStaticEntity::SelectLights(CM2Lighting* lighting) {
    if (CWorld::farFog > this->distanceToCamera) {
        if (this->flags & MAPOBJ_FLAG_UNPLACED) {
            this->flags = static_cast<MapObjFlag>(this->flags & ~MAPOBJ_FLAG_UNPLACED);
        }

        C3Vector diffuse = { 0.0f, 0.0f, 0.0f };
        C3Vector dir = { 0.0f, 0.0f, 0.0f };
        C3Vector ambient = { 0.0f, 0.0f, 0.0f };

        if (this->flags & MAPOBJ_FLAG_EXTERIOR) {
            CM2Light* light = &CMap::s_mapLight->light;

            diffuse.x = light->m_dirColor.x * this->diffuseLightScale;
            diffuse.y = light->m_dirColor.y * this->diffuseLightScale;
            diffuse.z = light->m_dirColor.z * this->diffuseLightScale;

            dir = light->m_dir;

            ambient = C3Vector(this->m2AmbientColor);
        } else {
            diffuse = C3Vector(this->m2DiffuseColor);
            diffuse.x *= this->diffuseLightScale;
            diffuse.y *= this->diffuseLightScale;
            diffuse.z *= this->diffuseLightScale;

            ambient = C3Vector(this->m2AmbientColor);

            dir = CMapStaticEntity::s_interiorSunDir;

            if ((this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT) != 0) {
                DayNight::DNInfo* dayNight = DayNight::GetInfo();
                float blend = this->m2DiffuseColor.a / 255.0f;

                dir.x += (dayNight->light1.dir.x - dir.x) * blend;
                dir.y += (dayNight->light1.dir.y - dir.y) * blend;
                dir.z += (dayNight->light1.dir.z - dir.z) * blend;

                dir.Normalize();
            }
        }

        if ((this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_USE_CHARACTER_AMBIENT) != 0) {
            ambient.x *= CMapStaticEntity::s_characterAmbient;
            ambient.y *= CMapStaticEntity::s_characterAmbient;
            ambient.z *= CMapStaticEntity::s_characterAmbient;

            if (ambient.x >= 1.0f) {
                ambient.x = 1.0f;
            }

            if (ambient.y >= 1.0f) {
                ambient.y = 1.0f;
            }

            if (ambient.z >= 1.0f) {
                ambient.z = 1.0f;
            }
        }

        lighting->AddAmbient(ambient);
        lighting->AddDiffuse(diffuse, dir);
    }

    DayNight::DNInfo* dayNight = DayNight::GetInfo();

    lighting->m_hasRoomFog = (this->flags & MAPOBJ_FLAG_INT_FOG) != 0;

    if ((this->flags & MAPOBJ_FLAG_INT_FOG) != 0) {
        lighting->SetFog(C3Vector(dayNight->fogInterior.color), dayNight->fogInterior.start, dayNight->fogInterior.end, dayNight->fogInterior.density);
    } else {
        lighting->SetFog(C3Vector(dayNight->fog.color), dayNight->fog.start, dayNight->fog.end, dayNight->fog.density);
    }
}

FogQ FogQueue::Pop() {
    FogQ top = (*this)[1];
    FogQ last = (*this)[this->Used() - 1];

    if (this->Used()) {
        this->Erase(this->Used() - 1, 1);
    }

    if (this->Used() < 2) {
        return top;
    }

    uint32_t limit = this->Used() - 1;
    uint32_t half = limit >> 1;
    uint32_t index = 1;

    if (half) {
        while (true) {
            uint32_t child = 2 * index;

            if (child < limit && (*this)[child].dist <= (*this)[child + 1].dist) {
                child++;
            }

            if (last.dist >= (*this)[child].dist) {
                break;
            }

            (*this)[index] = (*this)[child];
            index = child;

            if (child > half) {
                break;
            }
        }
    }

    (*this)[index] = last;

    return top;
}

void CMapEntity::QueryLiquidSounds(TSGrowableArray<World::LiquidQueryResult>& results, uint32_t* distance) {
    if (!(this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE)) {
        return;
    }

    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (!(ref->GetType() & CMapBaseObj::Type_MapObjDefGroup)) {
            continue;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        C3Vector position = this->position * mapObjDef->invMat;
        const float scale = CWorldMath::UniformScale(mapObjDef->mat);

        if (scale == 1.0f) {
            mapObj->QueryLiquidSounds(mapObjDefGroup->groupNum, mapObjDefGroup->groupNum, 0, distance, position, results);
            continue;
        }

        // The building keeps the nearest liquid of each type by comparing lengths in its own yards. At another size
        // those are not the yards of what was found before: it is asked into a list of its own, what it found is put
        // in yards of the world, and the nearest of each type is kept.
        TSGrowableArray<World::LiquidQueryResult> own;
        mapObj->QueryLiquidSounds(mapObjDefGroup->groupNum, mapObjDefGroup->groupNum, 0, distance, position, own);

        for (uint32_t i = 0; i < own.Count(); i++) {
            World::LiquidQueryResult found = own[i];
            found.m_offset.x *= scale;
            found.m_offset.y *= scale;
            found.m_offset.z *= scale;

            World::LiquidQueryResult* held = nullptr;

            for (uint32_t j = 0; j < results.Count() && !held; j++) {
                held = results[j].m_liquidType == found.m_liquidType ? &results[j] : nullptr;
            }

            if (!held) {
                *results.New() = found;
            } else if (found.m_offset.SquaredMag() < held->m_offset.SquaredMag()) {
                *held = found;
            }
        }
    }
}

void CMapEntity::Tick() {
    int32_t step = static_cast<int32_t>((FrameTime::s_tickTimeSec + FrameTime::s_tickTimeSec) * 255.0f);

    if (step < 1) {
        step = 1;
    }

    int32_t r = this->m2AmbientColor.r;
    int32_t g = this->m2AmbientColor.g;
    int32_t b = this->m2AmbientColor.b;
    int32_t targetR = this->targetAmbientColor.r;
    int32_t targetG = this->targetAmbientColor.g;
    int32_t targetB = this->targetAmbientColor.b;
    BOOL changed = 0;

    if (targetR - r) {
        changed = 1;

        if (targetR - r <= 0) {
            r -= step;

            if (r < targetR) {
                r = targetR;
            }
        } else {
            r += step;

            if (r > targetR) {
                r = targetR;
            }
        }
    }

    if (targetG - g) {
        changed = 1;

        if (targetG - g <= 0) {
            g -= step;

            if (g < targetG) {
                g = targetG;
            }
        } else {
            g += step;

            if (g > targetG) {
                g = targetG;
            }
        }
    }

    if (targetB - b) {
        changed = 1;

        if (targetB - b <= 0) {
            b -= step;

            if (b < targetB) {
                b = targetB;
            }
        } else {
            b += step;

            if (b > targetB) {
                b = targetB;
            }
        }
    }

    this->m2AmbientColor.r = static_cast<uint8_t>(r);
    this->m2AmbientColor.g = static_cast<uint8_t>(g);
    this->m2AmbientColor.b = static_cast<uint8_t>(b);

    if (!(this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE) && !changed) {
        CImVector ambient = DayNight::GetInfo()->light1.ambient;
        this->m2AmbientColor = ambient;
        this->targetAmbientColor = ambient;
    }

    float rate = FrameTime::s_tickTimeSec * dirLightScaleRate;
    float delta = this->diffuseLightScale - this->targetDiffuseLightScale;

    if (0.0f != delta) {
        if (delta >= 0.0f) {
            this->diffuseLightScale = this->diffuseLightScale - rate;

            if (this->diffuseLightScale < this->targetDiffuseLightScale) {
                this->diffuseLightScale = this->targetDiffuseLightScale;
            }
        } else {
            this->diffuseLightScale = rate + this->diffuseLightScale;

            if (this->diffuseLightScale > this->targetDiffuseLightScale) {
                this->diffuseLightScale = this->targetDiffuseLightScale;
            }
        }
    }

    if (this->diffuseLightScale > 1.0f) {
        this->diffuseLightScale = 1.0f;
    }

    if (!this->m_parentLinkList.Head()) {
        CMap::UpdateEntity(this);
    }
}

bool CMapStaticEntity::GetMapObjAndGroup(CMapObjDef*& mapObjDef, CMapObj*& mapObj, CMapObjDefGroup*& mapObjDefGroup, CMapObjGroup*& mapObjGroup, int32_t skipHidden) {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (!(ref->GetType() & CMapBaseObj::Type_MapObjDefGroup)) {
            continue;
        }

        mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);

        if (skipHidden && (mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT)) {
            continue;
        }

        mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        mapObjGroup = mapObj->GetGroup(mapObjDefGroup->groupNum, 0);

        if (mapObjGroup) {
            return true;
        }
    }

    return false;
}

bool CMapEntity::UpdateMapObjLiquid() {
    this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_STATE_MASK;
    CMapObjDef* mapObjDef;
    CMapObj* mapObj;
    CMapObjDefGroup* mapObjDefGroup;
    CMapObjGroup* mapObjGroup;

    if (!this->GetMapObjAndGroup(mapObjDef, mapObj, mapObjDefGroup, mapObjGroup, 0)) {
        return false;
    }

    C3Vector local = C3Vector(this->position.x, this->position.y, this->bbox.b.z) * mapObjDef->invMat;
    int32_t lqWhich;
    float level;

    if (!mapObjGroup->QueryLiquid(local, &lqWhich, &level)) {
        return false;
    }

    this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_IN_LIQUID;
    C3Vector world = C3Vector(local.x, local.y, level) * mapObjDef->mat;
    this->liquidHeight = world.z;

    if (world.z <= this->bbox.t.z) {
        this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
    } else {
        this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
    }

    STORM_ASSERT(static_cast<uint32_t>(lqWhich) < 65536);
    this->liquidType = static_cast<uint16_t>(lqWhich);
    return true;
}

bool CMapEntity::QueryInteriorLighting(CMapObjDef* mapObjDef, int32_t groupNum, uint32_t* faceIndex, C3Vector* pos) {
    CImVector color;
    *reinterpret_cast<uint32_t*>(&color) = 0;
    uint8_t flag;
    bool result;

    if (faceIndex) {
        C3Vector local = *pos * mapObjDef->invMat;
        result = mapObjDef->mapObj->QueryLighting(groupNum, local, *faceIndex, mapObjDef->doodadSet, &color, &flag);
    } else {
        C3Vector local = this->position * mapObjDef->invMat;
        C3Segment seg;
        // A yard over the place and twelve under it, in yards of the world.
        const float toBuilding = 1.0f / CWorldMath::UniformScale(mapObjDef->mat);
        seg.start = C3Vector(local.x, local.y, local.z + 1.0f * toBuilding);
        seg.end = C3Vector(local.x, local.y, local.z - 12.0f * toBuilding);
        result = mapObjDef->mapObj->QueryLighting(groupNum, seg, mapObjDef->doodadSet, &color, &flag);
    }

    if (!result) {
        return result;
    }

    CImVector limit;
    *reinterpret_cast<uint32_t*>(&limit) = MIN_INTERIOR_DIRCOLOR;
    this->AdjustLightmap(&color, &this->m2DiffuseColor, limit, &this->targetAmbientColor, MAX_AMBIENT);

    if (!flag) {
        this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT;
        return result;
    }

    DayNight::DNInfo* info = DayNight::GetInfo();
    uint8_t alpha = color.a;

    if (alpha) {
        this->m2DiffuseColor.InterpColor(alpha, &info->light1.diffuse);
        this->targetAmbientColor.InterpColor(alpha, &info->light1.ambient);
    }

    this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT;
    this->m2DiffuseColor.a = color.a;
    return result;
}

int32_t CMapEntity::QueryMapObjZoneName(const char** zoneName) {
    CMapObjDef* mapObjDef;
    CMapObj* mapObj;
    CMapObjDefGroup* mapObjDefGroup;
    CMapObjGroup* mapObjGroup;

    if (!this->GetMapObjAndGroup(mapObjDef, mapObj, mapObjDefGroup, mapObjGroup, 1)) {
        return 0;
    }

    *zoneName = "";
    WMOAreaTableRec* rec = GetWMOAreaRec(mapObjDef->mapObj->root->areaRootId, mapObjDef->nameSet, -1);

    if (rec) {
        const char* name = rec->m_AreaName_lang;

        if (!*name) {
            int32_t areaId = rec->m_areaTableID;

            if (!areaId) {
                areaId = CMap::QueryAreaIdTerrain(&this->position);

                if (!areaId) {
                    return 1;
                }
            }

            AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

            if (!area) {
                return 1;
            }

            name = area->m_AreaName_lang;
        }

        *zoneName = name;
    }

    return 1;
}

int32_t CMapEntity::QueryMapObjSubzoneName(const char** subzoneName, int32_t* areaId) {
    CMapObjDef* mapObjDef;
    CMapObj* mapObj;
    CMapObjDefGroup* mapObjDefGroup;
    CMapObjGroup* mapObjGroup;

    if (!this->GetMapObjAndGroup(mapObjDef, mapObj, mapObjDefGroup, mapObjGroup, 1)) {
        return 0;
    }

    if (!mapObjDefGroup->subzoneName) {
        WMOAreaTableRec* rec = GetWMOAreaRec(mapObj->root->areaRootId, mapObjDef->nameSet, mapObjGroup->data->areaGroupId);
        mapObjDefGroup->subzoneName = rec ? rec->m_AreaName_lang : "";
    }

    *subzoneName = mapObjDefGroup->subzoneName;

    if (mapObjDefGroup->groupNum) {
        *areaId = mapObjDefGroup->groupNum;
    }

    return 1;
}

bool CMapEntity::QueryMapObjAreaTable(WMOAreaTableRec** groupRec, WMOAreaTableRec** rootRec, int32_t* wmoGroupId) {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (ref->GetType() & CMapBaseObj::Type_Chunk) {
            break;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        CMapObjGroup* group = mapObj->GetGroup(mapObjDefGroup->groupNum, 0);

        if (group && (!(group->flags & BuildingGroup::F_EXTERIOR) || !(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT))) {
            *wmoGroupId = group->data->areaGroupId;
            *groupRec = GetWMOAreaRec(mapObj->root->areaRootId, mapObjDef->nameSet, group->data->areaGroupId);
            WMOAreaTableRec* rec = GetWMOAreaRec(mapObj->root->areaRootId, mapObjDef->nameSet, -1);
            *rootRec = rec;
            return *groupRec && rec;
        }
    }

    return false;
}

bool CMapEntity::QueryMapObjIDs(int32_t* wmoId, int32_t* wmoHash, int32_t* groupNum) {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (ref->GetType() & CMapBaseObj::Type_Chunk) {
            break;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        uint8_t groupFlags = static_cast<uint8_t>(mapObj->GetGroupFlags(mapObjDefGroup->groupNum));

        if (!(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT) || !(groupFlags & BuildingGroup::F_EXTERIOR)) {
            *wmoId = mapObj->root->areaRootId;
            *wmoHash = mapObjDef->mapObj->m_hashval;
            *groupNum = mapObjDefGroup->groupNum;
            return true;
        }
    }

    return false;
}

int32_t CMapEntity::QueryInterior() {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (ref->GetType() & CMapBaseObj::Type_Chunk) {
            break;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        CMapObjGroup* group = mapObj->GetGroup(mapObjDefGroup->groupNum, 0);

        if (group) {
            if (!(group->flags & BuildingGroup::F_EXTERIOR)) {
                return 1;
            }

            if (!(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT)) {
                break;
            }
        }
    }

    return 0;
}

int32_t CMapEntity::QueryMapObjFileName(const char** fileName) {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (ref->GetType() & CMapBaseObj::Type_Chunk) {
            *fileName = nullptr;
            return 0;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        CMapObjGroup* group = mapObj->GetGroup(mapObjDefGroup->groupNum, 0);

        if (group && (!(group->flags & BuildingGroup::F_EXTERIOR) || !(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT))) {
            *fileName = mapObj->wmoName;
            return 1;
        }
    }

    return 0;
}

bool CMapEntity::QueryMapObjMinimap(CAaBox* box, TSStackArray<MINIMAPQUADINFO>* quads, uint32_t maxQuads, int32_t inside, uint8_t indoorArea) {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (ref->GetType() & CMapBaseObj::Type_Chunk) {
            return false;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);
        uint8_t groupFlags = static_cast<uint8_t>(mapObj->GetGroupFlags(mapObjDefGroup->groupNum));

        if (!(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT) || !(groupFlags & BuildingGroup::F_EXTERIOR)) {
            if (!(groupFlags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK)) {
                indoorArea = 0;
            }

            CAaBox local;
            local.b = C3Vector(0.0f, 0.0f, 0.0f);
            local.t = C3Vector(0.0f, 0.0f, 0.0f);
            CWorldMath::TransformAABox(mapObjDef->invMat, *box, local);
            return mapObj->QueryMapObjMinimap(mapObjDefGroup->groupNum, &local, quads, maxQuads, inside, indoorArea);
        }
    }

    return false;
}

bool CMapEntity::QueryMapObjMatrix(C44Matrix* mtx, C44Matrix* invMtx) {
    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
        CMapBaseObj* ref = link->ref;

        if (ref->GetType() & CMapBaseObj::Type_Chunk) {
            return false;
        }

        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(ref);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(ref->m_parentLinkList.Head()->ref);
        STORM_ASSERT(mapObjDef->GetType() & Type_MapObjDef);
        CMapObj* mapObj = mapObjDef->mapObj;
        STORM_ASSERT(mapObj);

        if (!(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT)) {
            if (mtx) {
                *mtx = mapObjDef->mat;
            }

            if (invMtx) {
                *invMtx = mapObjDef->invMat;
            }

            return true;
        }

        CMapObjGroup* mapObjGroup = mapObj->GetGroup(mapObjDefGroup->groupNum, 0);

        if (mapObjGroup && !(mapObjGroup->flags & BuildingGroup::F_EXTERIOR)) {
            if (mtx) {
                *mtx = mapObjDef->mat;
            }

            if (invMtx) {
                *invMtx = mapObjDef->invMat;
            }

            return true;
        }
    }

    return false;
}

CMapEntity::~CMapEntity() {
    STORM_ASSERT(m_refCount == 0);
}
