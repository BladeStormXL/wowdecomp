#include "game/world/doodads/MapDoodadDef.h"
#include "engine/storm/storm.h"
#include "game/entities/units/Types.h"
#include "game/world/lighting/WorldLightingConstants.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaSphere.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "game/world/visibility/WorldView.h"
#include "engine/models/M2Scene.h"
#include "game/world/lighting/DayNight.h"
#include "engine/math/geometry/C3Segment.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapDefs.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include <cfloat>
#include <malloc.h>
#include <cstring>
#include <cmath>
#include "engine/base/Handle.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/base/RCString.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPC.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/platform/Processor.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/C34Matrix.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/geometry/CWFrustum.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/math/NTempest.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/entities/objects/WGUID.h"
#include "game/world/Barrier.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/map/FVBBList.h"
#include "game/world/time/FrameTime.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/liquid/MapChunkLiquid.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/map/MapEntity.h"
#include "game/world/map/MapLoad.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/liquid/WaterRipple.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "game/world/WorldParam.h"
#include "engine/graphics/device/Gx.h"
#include "engine/console/ConsoleVar.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/data/records/TerrainTypeRec.h"

// VERIFY: 2d4db79f manual
// OFFSET: 0x007BDB10
void CMapDoodadDef::UpdateBounds() {
    CAaBox box;
    CAaSphere sphere;
    sphere.r = 0.0f;
    CAaBox collisionBox;

    if (this->model) {
        box = this->model->GetBoundingBox();
        sphere = this->model->GetBoundingSphere();

        CM2Model* model = this->model;

        if (!(model->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED)) {
            model->WaitForLoad(nullptr);
        }

        collisionBox = model->m_shared->m_data->collisionBounds.m_extent;
    }

    this->sphere.c = sphere.c * this->mat;
    this->sphere.r = this->scale * sphere.r;

    if (box.b.x <= box.t.x || box.b.y <= box.t.y || box.b.z <= box.t.z) {
        CWorldMath::TransformAABox(this->mat, box, this->bbox);
    } else {
        this->bbox.b = this->position;
        this->bbox.t = this->position;
    }

    CWorldMath::TransformAABox(this->mat, collisionBox, this->collideExt);

    C3Vector center;
    center.x = (collisionBox.t.x + collisionBox.b.x) * 0.5f;
    center.y = (collisionBox.t.y + collisionBox.b.y) * 0.5f;
    center.z = 0.5f * (collisionBox.t.z + collisionBox.b.z);
    this->visCenter = center * this->mat;

    float size = this->bbox.t.x - this->bbox.b.x;

    if (this->bbox.t.y - this->bbox.b.y >= size) {
        size = this->bbox.t.y - this->bbox.b.y;
    }

    if (this->bbox.t.z - this->bbox.b.z >= size) {
        size = this->bbox.t.z - this->bbox.b.z;
    }

    uint8_t fadeLevel;

    for (fadeLevel = 0; fadeLevel < 4; fadeLevel++) {
        if (size <= CWorldView::s_fadeSize[fadeLevel]) {
            break;
        }
    }

    this->fadeLevel = fadeLevel;

    if (!(CWorld::enables & Enables::Enable_ObjectFadeZFill) && fadeLevel < 3) {
        this->model->m_runtimeFlags &= ~M2_FLAGS::M2_DEPTH_SORT_ALLOWED;
    }
}

// VERIFY: f560b093 manual
// OFFSET: 0x007C1150
void CMapDoodadDef::SelectLights(CM2Lighting* lighting) {
    if (this->flags & MAPOBJ_FLAG_INTERIOR) {
        lighting->AddAmbient(C3Vector(this->m2AmbientColor));
        lighting->AddDiffuse(C3Vector(this->m2DiffuseColor), CMapStaticEntity::s_interiorSunDir);
    } else {
        CM2Light* light = &CMap::s_mapLight->light;
        lighting->AddAmbient(light->m_ambColor);

        float scale = this->diffuseLightScale;
        C3Vector dir = light->m_dir;
        lighting->AddDiffuse(C3Vector(light->m_dirColor.x * scale, light->m_dirColor.y * scale, scale * light->m_dirColor.z), dir);
    }

    DayNight::DNInfo* dayNight = DayNight::GetInfo();

    if (this->flags & MAPOBJ_FLAG_INT_FOG) {
        lighting->SetFog(C3Vector(dayNight->fogInterior.color), dayNight->fogInterior.start, dayNight->fogInterior.end, dayNight->fogInterior.density);
    } else {
        lighting->SetFog(C3Vector(dayNight->fog.color), dayNight->fog.start, dayNight->fog.end, dayNight->fog.density);
    }

    if (this->flags & MAPOBJ_FLAG_INTERIOR) {
        lighting->m_flags |= CM2Lighting::INTERIOR;
    } else {
        lighting->m_flags &= ~CM2Lighting::INTERIOR;
    }
}

// VERIFY: fc0f43f4 manual
// OFFSET: 0x007C21E0
CMapDoodadDef::CMapDoodadDef() {
    this->AddType(CMapBaseObj::Type_DoodadDef);
    this->model = nullptr;
    this->shadowTags[0] = 0;
    this->shadowTags[1] = 0;
    this->collisionGuid = WOWGUID();
    this->wmoSpecialDoodadSet = 0;
}

// VERIFY: cf40d12f manual
// OFFSET: 0x007C23F0
void CMapDoodadDef::SelectUnderwater(CM2Lighting* lighting) {
    if (!(this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_QUERY_CACHED)) {
        this->staticFlags = (this->staticFlags & ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_CACHE_MASK) | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_QUERY_CACHED;

        for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link; link = this->m_parentLinkList.Next(link)) {
            CMapBaseObj* parent = link->ref;

            if (!(parent->GetType() & CMapBaseObj::Type_MapObjDefGroup)) {
                this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_QUERY_CACHED;
                C3Vector pos(this->position.x, this->position.y, this->bbox.b.z);
                int32_t liquidType;

                if (CMap::QueryLiquidTerrain(&pos, &liquidType, &this->liquidHeight, 0)) {
                    this->diffuseLightScale = 1.0f;
                    this->staticFlags = (this->staticFlags & ~(MAP_STATIC_FLAGS::MAP_STATIC_FLAG_SHADOWED | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_IN_LIQUID)) | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_IN_LIQUID;

                    if (this->liquidHeight <= this->bbox.t.z) {
                        this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
                    } else {
                        this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
                    }
                }

                break;
            }

            CMapObjDefGroup* defGroup = static_cast<CMapObjDefGroup*>(parent);
            CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(defGroup->m_parentLinkList.Head()->ref);
            CMapObjGroup* group = mapObjDef->mapObj->GetGroup(defGroup->groupNum, 0);

            if (!group) {
                this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_QUERY_CACHED;
                continue;
            }

            C3Vector localPos = C3Vector(this->position.x, this->position.y, this->bbox.b.z) * mapObjDef->invMat;
            int32_t liquidType;
            float level;

            if (group->QueryLiquid(localPos, &liquidType, &level)) {
                this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_IN_LIQUID;
                C3Vector surface = C3Vector(localPos.x, localPos.y, level) * mapObjDef->mat;
                this->liquidHeight = surface.z;

                if (this->liquidHeight <= this->bbox.t.z) {
                    this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
                } else {
                    this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP;
                }

                this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_QUERY_CACHED;
                break;
            }
        }
    }

    this->CMapStaticEntity::SelectUnderwater(lighting);
}

// VERIFY: c4018711 auto
// OFFSET: 0x007C2A70
void CMap::LinkStaticEntitySingle2(CMapStaticEntity* entity) {
    // 12213: "entity->visCenter != C3Vector(9999999.9f)"
    STORM_ASSERT(entity->visCenter != C3Vector(9999999.9f, 9999999.9f, 9999999.9f));

    C3Vector top(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z + 0.1f);
    C3Vector bottom(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z - 1000.0f);

    int32_t lightingIndex = 0;
    int32_t interior = 0;
    BOOL hit = 0;
    MapObjIntersectData placement[2];
    MapObjIntersectData lighting[2];

    CMap::LinkStaticEntity(entity, top, bottom, top, interior, hit, placement, lighting);

    uint32_t isEntity = entity->GetType() & CMapBaseObj::Type_Entity;
    uint32_t groundType = 0xFFFFFFFF;

    if (!hit) {
        STORM_ASSERT(!interior);
        CMap::LinkObjectToMapExterior(entity);

        if (isEntity) {
            static_cast<CMapEntity*>(entity)->groundType = CMap::QueryGroundTypeTerrain(&entity->position, &groundType) ? groundType : -1;
        }

        entity->flags = static_cast<MapObjFlag>((entity->flags & ~MAPOBJ_FLAG_IN_MAPOBJ) | MAPOBJ_FLAG_EXTERIOR);
        return;
    }

    if (!lighting[0].mapObjDef) {
        lightingIndex = 1;
    }

    STORM_ASSERT(lighting[lightingIndex].mapObjDef);

    if (placement[0].mapObjDef) {
        CMap::LinkObjectToMapObjDefGroup(entity, placement[0].group);
    }

    if (placement[1].mapObjDef) {
        CMap::LinkObjectToMapObjDefGroup(entity, placement[1].group);
    }

    if (isEntity) {
        static_cast<CMapEntity*>(entity)->groundType = lighting[lightingIndex].mapObjDef->GetGroundType(lighting[lightingIndex].group->groupNum, lighting[lightingIndex].faceIndex);
    }

    entity->flags = static_cast<MapObjFlag>(entity->flags | MAPOBJ_FLAG_IN_MAPOBJ);

    if (!interior) {
        entity->flags = static_cast<MapObjFlag>(entity->flags | MAPOBJ_FLAG_EXTERIOR);
        return;
    }

    entity->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE;

    C3Vector pos(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z - (bottom.z - top.z) * lighting[lightingIndex].t);
    CMap::ClassifyStaticEntityLink(entity, lighting[lightingIndex].mapObjDef, lighting[lightingIndex].group, lighting[lightingIndex].faceIndex, &pos);
}

// VERIFY: 68d8dacb manual
// OFFSET: 0x007C2BF0
void CMap::LinkStaticEntityMultiple2ToMapObjDefExterior(CMapStaticEntity* entity) {
    for (CMapObjDef* mapObjDef = CMap::mapObjDefHash.m_fulllist.Head(); mapObjDef; mapObjDef = CMap::mapObjDefHash.Next(mapObjDef)) {
        if (mapObjDef->flags & MAPOBJ_FLAG_DISABLED) {
            continue;
        }

        CMapObj* mapObj = mapObjDef->mapObj;

        if (!mapObj || !mapObj->isGroupLoaded) {
            continue;
        }

        CAaBox box;
        CWorldMath::TransformAABox(mapObjDef->invMat, entity->bbox, box);

        if (!mapObj->TestBounds(box)) {
            continue;
        }

        for (CMapBaseObjLink* link = mapObjDef->groupLinkList.Head(); link; link = mapObjDef->groupLinkList.Next(link)) {
            CMapObjDefGroup* group = static_cast<CMapObjDefGroup*>(link->owner);
            uint32_t groupFlags = mapObj->GetGroupFlags(group->groupNum);

            if (!(groupFlags & (CMapObjGroup::MOGP_FLAGS::F_ALWAYS_DRAW | CMapObjGroup::MOGP_FLAGS::F_UNKNOWN_0x400000 | CMapObjGroup::MOGP_FLAGS::F_UNREACHABLE)) && (groupFlags & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR) && mapObj->TestGroupBounds(box, group->groupNum, 1)) {
                CMap::LinkObjectToMapObjDefGroup(entity, group);
            }
        }
    }
}

// VERIFY: 3091ac75 manual
// OFFSET: 0x007C2D30
void CMap::LinkStaticEntityMultiple2ToMapObjDefInterior(CMapStaticEntity* entity, CMapObjDef* mapObjDef, CMapObjDefGroup* mapObjDefGroup) {
    CMapObj* mapObj = mapObjDef->mapObj;

    if (!mapObj || !mapObj->isGroupLoaded) {
        return;
    }

    CAaBox box;
    CWorldMath::TransformAABox(mapObjDef->invMat, entity->bbox, box);

    if (!mapObj->TestBounds(box)) {
        return;
    }

    CMap::LinkObjectToMapObjDefGroup(entity, mapObjDefGroup);

    for (CMapBaseObjLink* link = mapObjDef->groupLinkList.Head(); link; link = mapObjDef->groupLinkList.Next(link)) {
        CMapObjDefGroup* group = static_cast<CMapObjDefGroup*>(link->owner);

        if (group != mapObjDefGroup && !(mapObj->GetGroupFlags(group->groupNum) & (CMapObjGroup::MOGP_FLAGS::F_ALWAYS_DRAW | CMapObjGroup::MOGP_FLAGS::F_UNKNOWN_0x400000 | CMapObjGroup::MOGP_FLAGS::F_UNREACHABLE | CMapObjGroup::MOGP_FLAGS::F_EXTERIOR)) && mapObj->TestGroupBounds(box, group->groupNum, 1)) {
            CMap::LinkObjectToMapObjDefGroup(entity, group);
        }
    }
}

// VERIFY: e348a76f auto
// OFFSET: 0x007C2E70
void CMap::LinkStaticEntityMultiple2(CMapStaticEntity* entity) {
    C3Vector top(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z + 4.0f);
    C3Vector bottom(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z - 1000.0f);
    C3Vector mid(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z + 0.15f);

    float boxTop = entity->bbox.t.z + 0.1f;

    if (boxTop < top.z) {
        top.z = boxTop;
    }

    int32_t interior = 0;
    BOOL hit;
    MapObjIntersectData placement[2];
    MapObjIntersectData lighting[2];

    CMap::LinkStaticEntity(entity, top, bottom, mid, interior, hit, placement, lighting);

    if (interior) {
        STORM_ASSERT(placement[0].mapObjDef);
        STORM_ASSERT(lighting[0].mapObjDef);
        CMap::LinkStaticEntityMultiple2ToMapObjDefInterior(entity, placement[0].mapObjDef, placement[0].group);
        entity->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE;

        C3Vector pos(entity->visCenter.x, entity->visCenter.y, entity->visCenter.z - (bottom.z - top.z) * lighting[0].t);
        CMap::ClassifyStaticEntityLink(entity, lighting[0].mapObjDef, lighting[0].group, lighting[0].faceIndex, &pos);
    } else {
        CMap::LinkStaticEntityMultiple2ToMapObjDefExterior(entity);
        CMap::LinkObjectToMapExterior(entity);
        entity->flags = static_cast<MapObjFlag>(entity->flags | MAPOBJ_FLAG_EXTERIOR);
    }
}

// VERIFY: 9bd1ba20 manual
// OFFSET: 0x007BDA70
void CMapDoodadDef::CreateModel(const char* fileName, CMapDoodadDef* doodadDef, BOOL waitForLoad, BOOL initializeOnDemand) {
    CM2Model* model = World::s_m2Scene->CreateModel(fileName, initializeOnDemand ? CM2Model::INSTANCE_INITIALIZE_ON_DEMAND : 0);
    doodadDef->model = model;

    if (!model) {
        return;
    }

    model->SetWorldTransform(doodadDef->mat);
    doodadDef->model->SetEventCallback(CMapStaticEntity::ModelEventCallback, reinterpret_cast<uintptr_t>(doodadDef));
    doodadDef->model->m_lightingCallback = CMapStaticEntity::ModelLightingCallback;
    doodadDef->model->m_lightingArg = doodadDef;
    doodadDef->model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);

    if (waitForLoad) {
        doodadDef->model->IsLoaded(1, 0);
    }
}

// VERIFY: 5cc39abd manual
// OFFSET: 0x007C1380
void CMapDoodadDef::Update(const C44Matrix& newMat) {
    if (!this->model) {
        return;
    }

    this->flags = static_cast<MapObjFlag>(this->flags | MAPOBJ_FLAG_UNPLACED);
    this->position.x = this->lMat.d0;
    this->position.y = this->lMat.d1;
    this->position.z = this->lMat.d2;
    this->position *= newMat;
    this->mat = this->lMat * newMat;
    CAaBox box;
    box.b = C3Vector(0.0f, 0.0f, 0.0f);
    box.t = C3Vector(0.0f, 0.0f, 0.0f);
    CAaBox collisionBox;
    collisionBox.b = C3Vector(0.0f, 0.0f, 0.0f);
    collisionBox.t = C3Vector(0.0f, 0.0f, 0.0f);
    CAaSphere localSphere;
    localSphere.c = C3Vector(0.0f, 0.0f, 0.0f);
    localSphere.r = 0.0f;

    if (this->model->IsLoaded(0, 0)) {
        box = this->model->GetBoundingBox();
        CM2Model* model = this->model;

        if (!(model->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED)) {
            model->WaitForLoad(nullptr);
        }

        collisionBox = model->m_shared->m_data->collisionBounds.m_extent;
        localSphere = this->model->GetBoundingSphere();
    } else {
        collisionBox = this->model->m_shared->m_boundingBox;
    }

    this->sphere.c = localSphere.c * this->mat;
    this->sphere.r = this->scale * localSphere.r;
    CWorldMath::TransformAABox(this->mat, box, this->bbox);
    CWorldMath::TransformAABox(this->mat, collisionBox, this->collideExt);
    CM2Model* model = this->model;
    model->SetWorldTransform(this->mat);
    SI2::Set3DPosition(&this->soundKitObject, &this->position);
}

// VERIFY: 33a4955f manual
// OFFSET: 0x007C1C40
bool CMapDoodadDef::QueryInteriorLighting(CMapObjDef* mapObjDef, int32_t groupNum, uint16_t* faceIndex, C3Vector* pos) {
    CImVector color;
    *reinterpret_cast<uint32_t*>(&color) = 0;
    uint8_t flag;
    bool result;

    if (faceIndex) {
        C3Vector local = *pos * mapObjDef->invMat;
        result = mapObjDef->mapObj->QueryLighting(groupNum, local, *faceIndex, &color, &flag);
    } else {
        C3Vector top(this->position.x, this->position.y, this->position.z + 1.5f);
        C3Vector start = top * mapObjDef->invMat;
        C3Vector bottom(this->position.x, this->position.y, this->position.z - 1760.0f);
        C3Vector end = bottom * mapObjDef->invMat;
        C3Segment seg;
        seg.start = start;
        seg.end = end;
        result = mapObjDef->mapObj->QueryLighting(groupNum, seg, &color, &flag);
    }

    if (!result) {
        return result;
    }

    CImVector limit;
    *reinterpret_cast<uint32_t*>(&limit) = MIN_INTERIOR_DIRCOLOR;
    this->AdjustLightmap(&color, &this->m2DiffuseColor, limit, &this->m2AmbientColor, MAX_AMBIENT);

    if (!flag) {
        this->staticFlags &= ~MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT;
        return result;
    }

    DayNight::DNInfo* info = DayNight::GetInfo();
    uint8_t alpha = color.a;

    if (alpha) {
        this->m2DiffuseColor.InterpColor(alpha, &info->light1.diffuse);
        this->m2AmbientColor.InterpColor(alpha, &info->light1.ambient);
    }

    this->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT;
    this->m2DiffuseColor.a = color.a;
    return result;
}

// VERIFY: aa96dd41 manual
// OFFSET: [0x007C2350, 0x007C2E40]
CMapDoodadDef::~CMapDoodadDef() {
}
