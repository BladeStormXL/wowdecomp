#include "game/world/buildings/BuildingData.h"
#include "game/world/terrain/TerrainRead.h"
#include "game/world/map/MapLoad.h"
#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include "engine/services/WorldFileNames.h"
#include "engine/console/IConsole.h"
#include "engine/math/cmath.h"
#include "engine/math/NTempest.h"
#include "engine/models/M2Model.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/sound/SoundInterface2.h"
#include "game/entities/objects/Types.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/map/CMap.h"
#include "game/entities/units/Types.h"
#include "game/world/lighting/WorldLightingConstants.h"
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
#include "engine/models/M2Light.h"
#include "engine/models/M2Scene.h"
#include "engine/platform/Processor.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/C34Matrix.h"
#include "engine/math/geometry/C3Segment.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/geometry/CWFrustum.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CiRect.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/entities/objects/WGUID.h"
#include "game/world/Barrier.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/map/FVBBList.h"
#include "game/world/time/FrameTime.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/liquid/MapChunkLiquid.h"
#include "game/world/map/MapEntity.h"
#include "game/world/lighting/MapFogs.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/map/MapLoad.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/map/Types.h"
#include "game/world/liquid/WaterRipple.h"
#include "game/world/World.h"
#include "game/world/visibility/WorldView.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "game/world/WorldParam.h"
#include "engine/graphics/device/Gx.h"
#include "engine/console/ConsoleVar.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/data/records/TerrainTypeRec.h"

void CMapStaticEntity::ModelLightingCallback(CM2Model* model, CM2Lighting* lighting, void* userArg) {
    CMapStaticEntity* entity = reinterpret_cast<CMapStaticEntity*>(userArg);

    lighting->m_flags |= CM2Lighting::SHADOW_MAP_ALLOWED;
    auto dayNight = DayNight::GetInfo();
    if (entity) {
        lighting->SetFog(C3Vector(dayNight->fog.color), dayNight->fog.start, dayNight->fog.end, dayNight->fog.density);
        entity->SelectLights(lighting);
        entity->SelectUnderwater(lighting);
        if ((entity->flags & MAPOBJ_FLAG_INTERIOR) != 0) {
            lighting->m_flags |= CM2Lighting::INTERIOR;
            return;
        }
    } else {
        lighting->AddAmbient(C3Vector(dayNight->light1.ambient));
        lighting->AddDiffuse(C3Vector(dayNight->light1.diffuse), dayNight->light1.dir);
    }
    lighting->m_flags &= ~CM2Lighting::INTERIOR;
}

CMapStaticEntity::~CMapStaticEntity() {
    if (this->model) {
        this->model->m_lightingCallback = nullptr;
        this->model->m_lightingArg = nullptr;
        this->model->Release();
    }
}

void CMapStaticEntity::ModelEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    CMapDoodadDef* doodadDef = reinterpret_cast<CMapDoodadDef*>(static_cast<uintptr_t>(param));

    switch (eventId) {
        case M2_EVENT_ID::PlayLoopingSoundKit_DSL: {
            if (SI2::IsPlaying(&doodadDef->soundKitObject) || SI2::IsTooCloseToExistingSoundKit(data, position)) {
                break;
            }

            SE2SoundKitProperties properties;
            properties.ResetToDefaults();
            properties.m_fadeInTime = 3.0f;
            properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
            properties.m_streaming = true;
            properties.m_software = 1;
            properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;

            SI2::PlaySoundKit(data, position, &doodadDef->soundKitObject, &properties, 0, nullptr, 1, 0);
            break;
        }

        case M2_EVENT_ID::PlayOneShotSoundKit_DSO:
            SI2::PlaySoundKit(data, position, nullptr, nullptr, 0, nullptr, 1, 0);
            break;

        case M2_EVENT_ID::StopSoundKit_DSE:
            SI2::StopSound(&doodadDef->soundKitObject, 0, -1.0f, 1);
            break;

        case M2_EVENT_ID::ObjectPackageEnterState2_EWT: {
            CGObject_C* object = ClntObjMgrObjectPtr(doodadDef->collisionGuid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

            if (object && object->IsTransport() && object->m_effectManager) {
                object->m_effectManager->EnterState(OBJECT_EFFECT_STATE_TRANSPORT_STOPPED, 1, 0);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_ACCELERATING, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_MOVING, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_DECELERATING, 1);
            }

            break;
        }

        case M2_EVENT_ID::ObjectPackageEnterState3_EAC: {
            CGObject_C* object = ClntObjMgrObjectPtr(doodadDef->collisionGuid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

            if (object && object->IsTransport() && object->m_effectManager) {
                object->m_effectManager->EnterState(OBJECT_EFFECT_STATE_TRANSPORT_ACCELERATING, 1, 0);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_STOPPED, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_MOVING, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_DECELERATING, 1);
            }

            break;
        }

        case M2_EVENT_ID::ObjectPackageEnterState4_EMV: {
            CGObject_C* object = ClntObjMgrObjectPtr(doodadDef->collisionGuid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

            if (object && object->IsTransport() && object->m_effectManager) {
                object->m_effectManager->EnterState(OBJECT_EFFECT_STATE_TRANSPORT_MOVING, 1, 0);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_ACCELERATING, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_STOPPED, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_DECELERATING, 1);
            }

            break;
        }

        case M2_EVENT_ID::ObjectPackageEnterState5_EDC: {
            CGObject_C* object = ClntObjMgrObjectPtr(doodadDef->collisionGuid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

            if (object && object->IsTransport() && object->m_effectManager) {
                object->m_effectManager->EnterState(OBJECT_EFFECT_STATE_TRANSPORT_DECELERATING, 1, 0);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_ACCELERATING, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_MOVING, 1);
                object->m_effectManager->ExitState(OBJECT_EFFECT_STATE_TRANSPORT_STOPPED, 1);
            }

            break;
        }

        default:
            break;
    }
}

CMapDoodadDef* CMap::CreateDoodadDef(const char* fileName, const C3Vector* position, float facing, BOOL waitForLoad) {
    STORM_ASSERT(fileName);
    STORM_ASSERT(bActive);

    int32_t id = CMap::uniqueId--;
    HASHKEY_DWORD key = { 0 };
    CMapDoodadDef* doodadDef = CMap::doodadDefHash.Ptr(id, key);
    STORM_ASSERT(doodadDef == nullptr);
    doodadDef = CMap::AllocDoodadDef();
    STORM_ASSERT(doodadDef);
    HASHKEY_DWORD insertKey = { 0 };
    CMap::doodadDefHash.Insert(doodadDef, id, insertKey);
    doodadDef->position = *position;
    doodadDef->scale = 1.0f;
    doodadDef->sphere.r = 0.0f;
    doodadDef->sphere.c = doodadDef->position;
    doodadDef->bbox.b = doodadDef->position;
    doodadDef->bbox.t = doodadDef->position;
    doodadDef->mat = C44Matrix();
    doodadDef->mat.d0 = position->x;
    doodadDef->mat.d1 = position->y;
    doodadDef->mat.d2 = position->z;
    doodadDef->mat.RotateAroundZ(facing);
    doodadDef->lMat = C44Matrix();
    doodadDef->flags = MAPOBJ_FLAG_UNPLACED;
    doodadDef->model = nullptr;
    CMapDoodadDef::CreateModel(fileName, doodadDef, waitForLoad, 0);

    return doodadDef;
}

namespace {

/// The setting modernModels as it was when the map was loaded, and the answers of CMap::FindModelByNumber since: an empty name for a
/// model that is not made.
bool s_modelsByNumber = true;
std::unordered_map<uint32_t, std::string> s_modelNames;

} // namespace

void CMap::LoadModelsByNumber() {
    s_modelsByNumber = CWorldParam::cvar_modernModels->m_intValue != 0;
    s_modelNames.clear();
}

const char* CMap::FindModelByNumber(uint32_t file) {
    if (!s_modelsByNumber) {
        return nullptr;
    }

    const auto [found, isNew] = s_modelNames.try_emplace(file);

    // Asked once for each number: every chunk a model stands on names it, and so does every tile and building that has it.
    if (isNew) {
        char name[260];
        // A file no table names may still be there under the name made of its number.
        const bool named = WorldFileNames::Find(file, "m2", name, sizeof(name));

        if (SFile::FileExists(name)) {
            found->second = name;
        } else {
            ConsoleWriteA(named ? "Model %u is missing: %s, left out of %s" : "Model %u has no name in the tables and no file %s: left out of %s", WARNING_COLOR, file, name, CMap::mapName);
        }
    }

    return found->second.empty() ? nullptr : found->second.c_str();
}

CMapDoodadDef* CMap::CreateDoodadDef(const char* fileName, const DoodadPlacement& placement, C3Vector* center) {
    const DoodadPlacement* def = &placement;
    STORM_ASSERT(bActive);

    HASHKEY_DWORD key = { 0 };
    CMapDoodadDef* doodadDef = CMap::doodadDefHash.Ptr(def->uniqueId, key);

    if (doodadDef) {
        return doodadDef;
    }

    doodadDef = CMap::AllocDoodadDef();
    STORM_ASSERT(doodadDef);
    HASHKEY_DWORD insertKey = { 0 };
    CMap::doodadDefHash.Insert(doodadDef, def->uniqueId, insertKey);
    CMap::doodadDefList.LinkToTail(doodadDef);

    doodadDef->position.x = -def->position.z;
    doodadDef->position.y = -def->position.x;
    doodadDef->position.z = def->position.y;
    doodadDef->position.x = doodadDef->position.x + center->x;
    doodadDef->position.y = center->y + doodadDef->position.y;
    doodadDef->position.z = center->z + doodadDef->position.z;

    doodadDef->sphere.c = doodadDef->position;
    doodadDef->bbox.b = doodadDef->position;
    doodadDef->bbox.t = doodadDef->position;
    doodadDef->scale = def->scale;
    doodadDef->sphere.r = 0.0f;
    doodadDef->flags = MAPOBJ_FLAG_UNPLACED;

    if (def->flags & DoodadPlacement::F_BIODOME) {
        doodadDef->flags = static_cast<MapObjFlag>(MAPOBJ_FLAG_BIODOME | MAPOBJ_FLAG_UNPLACED);
    }

    doodadDef->model = nullptr;

    float rotX = def->rotation.z * DEG_TO_RAD;
    float rotY = def->rotation.x * DEG_TO_RAD;
    float rotZ = DEG_TO_RAD * def->rotation.y;

    doodadDef->mat = C44Matrix();
    doodadDef->mat.d0 = doodadDef->position.x;
    doodadDef->mat.d1 = doodadDef->position.y;
    doodadDef->mat.d2 = doodadDef->position.z;
    doodadDef->mat.RotateAroundZ(rotZ + PI);
    doodadDef->mat.RotateAroundY(rotY);
    doodadDef->mat.RotateAroundX(rotX);
    doodadDef->mat.Scale(doodadDef->scale);
    doodadDef->lMat = C44Matrix();

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, CM2Model::INSTANCE_INITIALIZE_ON_DEMAND);
    doodadDef->model = model;

    if (model) {
        model->m_detailKind = DetailLevels::Kind::Doodad;
        model->SetWorldTransform(doodadDef->mat);
        doodadDef->model->SetEventCallback(CMapStaticEntity::ModelEventCallback, reinterpret_cast<uintptr_t>(doodadDef));
        doodadDef->model->m_lightingCallback = CMapStaticEntity::ModelLightingCallback;
        doodadDef->model->m_lightingArg = doodadDef;
        doodadDef->model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }

    return doodadDef;
}

CMapDoodadDef* CMap::CreateDoodadDef(uint32_t doodadRef, const BuildingDoodad* def, const char* name, uint32_t key, C44Matrix* mat, uint16_t doodadSet) {
    STORM_ASSERT(bActive);

    HASHKEY_DWORD hashKey = { key };
    CMapDoodadDef* doodadDef = CMap::doodadDefHash.Ptr(doodadRef, hashKey);

    if (doodadDef) {
        return doodadDef;
    }

    doodadDef = CMap::AllocDoodadDef();
    STORM_ASSERT(doodadDef);
    CMap::doodadDefHash.Insert(doodadDef, doodadRef, hashKey);
    CMap::doodadDefList.LinkToTail(doodadDef);

    doodadDef->position = def->pos;
    doodadDef->position *= *mat;
    doodadDef->scale = def->scale;
    doodadDef->sphere.c = doodadDef->position;
    doodadDef->sphere.r = 0.0f;
    doodadDef->bbox.b = doodadDef->position;
    doodadDef->bbox.t = doodadDef->position;
    doodadDef->wmoSpecialDoodadSet = doodadSet;
    doodadDef->flags = MAPOBJ_FLAG_UNPLACED;

    if (def->flags & BuildingDoodad::F_ACCEPT_PROJ_TEX) {
        doodadDef->flags = static_cast<MapObjFlag>(MAPOBJ_FLAG_PROJ_TEX | MAPOBJ_FLAG_UNPLACED);
    }

    doodadDef->model = nullptr;
    doodadDef->mat = C44Matrix();
    doodadDef->mat.Translate(def->pos);
    doodadDef->mat.Rotate(def->rot);
    doodadDef->mat.Scale(doodadDef->scale);
    doodadDef->lMat = doodadDef->mat;
    doodadDef->mat *= *mat;

    CImVector limit;
    *reinterpret_cast<uint32_t*>(&limit) = MIN_DOODAD_DIRCOLOR;
    // The colour the furniture of a room is lit with, multiplied by what a newer building gives for it. The alpha is not a colour.
    CImVector color = def->color;

    if (def->colorScale != 1.0f) {
        const auto scaled = [def](uint8_t value) { return static_cast<uint8_t>(std::clamp(static_cast<float>(value) * def->colorScale, 0.0f, 255.0f)); };
        color.r = scaled(color.r);
        color.g = scaled(color.g);
        color.b = scaled(color.b);
    }

    doodadDef->AdjustLightmap(&color, &doodadDef->m2DiffuseColor, limit, &doodadDef->m2AmbientColor, MAX_AMBIENT);

    CM2Model* model = World::s_m2Scene->CreateModel(name, CM2Model::INSTANCE_INITIALIZE_ON_DEMAND);
    doodadDef->model = model;

    if (model) {
        model->m_detailKind = DetailLevels::Kind::Doodad;
        model->SetWorldTransform(doodadDef->mat);
        doodadDef->model->SetEventCallback(CMapStaticEntity::ModelEventCallback, reinterpret_cast<uintptr_t>(doodadDef));
        doodadDef->model->m_lightingCallback = CMapStaticEntity::ModelLightingCallback;
        doodadDef->model->m_lightingArg = doodadDef;
        doodadDef->model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }

    return doodadDef;
}

CMapObjDef* CMap::CreateMapObjDef(const char* fileName, const C3Vector* position, float facing, BOOL waitLoad, uint32_t doodadSetCount, const int16_t* doodadSets, float* radius, uint32_t id) {
    STORM_ASSERT(fileName);

    uint32_t uniqueId = id;

    if (!id) {
        uniqueId = CMap::uniqueId--;
    }

    CMapObjDef* mapObjDef = CMap::mapObjDefHash.Ptr(uniqueId, CMap::s_mapObjDefHashKey);
    STORM_ASSERT(mapObjDef == nullptr);
    mapObjDef = CMap::AllocMapObjDef();
    STORM_ASSERT(mapObjDef);
    CMap::mapObjDefHash.Insert(mapObjDef, uniqueId, CMap::s_mapObjDefHashKey);
    CMapObj* mapObj = CMapObj::Create(const_cast<char*>(fileName));
    STORM_ASSERT(mapObj);
    mapObjDef->mapObj = mapObj;

    if (waitLoad && !mapObj->isGroupLoaded) {
        mapObj->WaitLoad();
    }

    mapObjDef->flags = MAPOBJ_FLAG_NONE;

    if (doodadSetCount) {
        mapObjDef->flags = MAPOBJ_FLAG_MAPOBJDEF;
    }

    mapObjDef->nameId = 0;
    mapObjDef->doodadSet = 0;
    mapObjDef->nameSet = 0;
    mapObjDef->position = *position;
    mapObjDef->objectGuid = WOWGUID();

    for (int32_t i = 0; i < 3; i++) {
        mapObjDef->doodadSetOverrides[i] = i < static_cast<int32_t>(doodadSetCount) ? doodadSets[i] : 0;
    }

    mapObjDef->mat = C44Matrix();
    mapObjDef->mat.d0 = position->x;
    mapObjDef->mat.d1 = position->y;
    mapObjDef->mat.d2 = position->z;
    mapObjDef->mat.RotateAroundZ(facing);
    mapObjDef->invMat = mapObjDef->mat.AffineInverse();

    if (mapObj->isGroupLoaded) {
        CAaBox bounds(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(0.0f, 0.0f, 0.0f));
        mapObj->GetBounds(mapObjDef->sphere);
        mapObjDef->sphere.c *= mapObjDef->mat;
        mapObj->GetBounds(&bounds);
        CWorldMath::TransformAABox(mapObjDef->mat, bounds, mapObjDef->bbox);
        mapObjDef->lightsArray.m_count = 0;
        return mapObjDef;
    }

    float sphereRadius;

    if (radius) {
        CAaBox extents;
        extents.b.x = *radius * -1.0f;
        extents.b.y = extents.b.x;
        extents.b.z = extents.b.x;
        extents.t.x = *radius;
        extents.t.y = *radius;
        extents.t.z = *radius;
        CWorldMath::TransformAABox(mapObjDef->mat, extents, mapObjDef->bbox);
        sphereRadius = *radius;
    } else {
        sphereRadius = 0.0f;
        mapObjDef->bbox.b = *position;
        mapObjDef->bbox.t = *position;
    }

    mapObjDef->sphere.c = *position;
    mapObjDef->sphere.r = sphereRadius;
    mapObjDef->lightsArray.m_count = 0;

    return mapObjDef;
}

CMapObjDef* CMap::CreateMapObjDef(const char* fileName, const BuildingPlacement& placement, C3Vector* center, bool cached) {
    const BuildingPlacement* mapObjectDef = &placement;
    CMapObjDef* mapObjDef;

    if (cached && (mapObjDef = CMap::mapObjDefHash.Ptr(mapObjectDef->uniqueId, CMap::s_mapObjDefHashKey)) != nullptr) {
        return mapObjDef;
    }

    mapObjDef = CMap::AllocMapObjDef();

    STORM_ASSERT(mapObjDef);

    if (cached) {
        CMap::mapObjDefHash.Insert(mapObjDef, mapObjectDef->uniqueId, CMap::s_mapObjDefHashKey);
    }

    mapObjDef->position.x = -mapObjectDef->position.z;
    mapObjDef->position.y = -mapObjectDef->position.x;
    mapObjDef->position.z = mapObjectDef->position.y;
    mapObjDef->position.x = center->x + mapObjDef->position.x;
    mapObjDef->position.y = mapObjDef->position.y + center->y;
    mapObjDef->position.z = center->z + mapObjDef->position.z;

    float rotX = mapObjectDef->rotation.z * DEG_TO_RAD;
    float rotY = mapObjectDef->rotation.x * DEG_TO_RAD;
    float rotZ = DEG_TO_RAD * mapObjectDef->rotation.y;

    mapObjDef->flags = MAPOBJ_FLAG_NONE;
    // Nothing reads the place of the name in its tile once the building is made.
    mapObjDef->nameId = 0;
    mapObjDef->doodadSet = mapObjectDef->doodadSet;
    mapObjDef->nameSet = mapObjectDef->nameSet;
    mapObjDef->objectGuid = WOWGUID();
    mapObjDef->doodadSetOverrides[0] = 0;
    mapObjDef->doodadSetOverrides[1] = 0;
    mapObjDef->doodadSetOverrides[2] = 0;

    mapObjDef->mat.Identity();
    mapObjDef->mat.d0 = mapObjDef->position.x;
    mapObjDef->mat.d1 = mapObjDef->position.y;
    mapObjDef->mat.d2 = mapObjDef->position.z;
    mapObjDef->mat.RotateAroundZ(rotZ + PI);
    mapObjDef->mat.RotateAroundY(rotY);
    mapObjDef->mat.RotateAroundX(rotX);

    // A building at the size of its file keeps the matrix it always had, to the bit.
    if (mapObjectDef->scale != 1.0f) {
        mapObjDef->mat.Scale(mapObjectDef->scale);
    }

    mapObjDef->invMat = mapObjDef->mat.AffineInverse(mapObjectDef->scale);

    mapObjDef->bbox.b.x = -mapObjectDef->extents.t.z;
    mapObjDef->bbox.b.y = -mapObjectDef->extents.t.x;
    mapObjDef->bbox.b.z = mapObjectDef->extents.b.y;
    mapObjDef->bbox.b.x = center->x + mapObjDef->bbox.b.x;
    mapObjDef->bbox.b.y = mapObjDef->bbox.b.y + center->y;
    mapObjDef->bbox.b.z = center->z + mapObjDef->bbox.b.z;
    mapObjDef->bbox.t.x = -mapObjectDef->extents.b.z;
    mapObjDef->bbox.t.y = -mapObjectDef->extents.b.x;
    mapObjDef->bbox.t.z = mapObjectDef->extents.t.y;
    mapObjDef->bbox.t.x = center->x + mapObjDef->bbox.t.x;
    mapObjDef->bbox.t.y = mapObjDef->bbox.t.y + center->y;
    mapObjDef->bbox.t.z = mapObjDef->bbox.t.z + center->z;

    mapObjDef->sphere.c.x = (mapObjDef->bbox.b.x + mapObjDef->bbox.t.x) * 0.5f;
    mapObjDef->sphere.c.y = (mapObjDef->bbox.t.y + mapObjDef->bbox.b.y) * 0.5f;
    mapObjDef->sphere.c.z = 0.5f * (mapObjDef->bbox.t.z + mapObjDef->bbox.b.z);
    float dz = mapObjDef->bbox.t.z - mapObjDef->sphere.c.z;
    float dy = mapObjDef->bbox.t.y - mapObjDef->sphere.c.y;
    float dx = mapObjDef->bbox.t.x - mapObjDef->sphere.c.x;
    mapObjDef->sphere.r = CMath::sqrt_(dx * dx + dy * dy + dz * dz);

    mapObjDef->lightsArray.m_count = 0;
    mapObjDef->mapObj = CMapObj::Create(const_cast<char*>(fileName));

    return mapObjDef;
}

/** Places the one building of a map that is a building. Its number is the map's own: no tile names it. */
void CMap::PlaceGlobalBuilding(const TerrainMap& map) {
    const BuildingPlacement& placement = map.globalBuilding;
    const uint32_t uniqueId = CMap::uniqueId--;
    CMapObjDef* mapObjDef = CMap::mapObjDefHash.Ptr(uniqueId, CMap::s_mapObjDefHashKey);

    if (!mapObjDef) {
        mapObjDef = CMap::AllocMapObjDef();
        CMap::mapObjDefHash.Insert(mapObjDef, uniqueId, CMap::s_mapObjDefHashKey);

        mapObjDef->position.x = -placement.position.z;
        mapObjDef->position.y = -placement.position.x;
        mapObjDef->position.z = placement.position.y;

        float rotX = placement.rotation.z * DEG_TO_RAD;
        float rotY = placement.rotation.x * DEG_TO_RAD;
        float rotZ = DEG_TO_RAD * placement.rotation.y;

        mapObjDef->flags = MAPOBJ_FLAG_NONE;
        // The names of a map of one building are its own: the place of this one in them is the first.
        mapObjDef->nameId = 0;
        mapObjDef->doodadSet = placement.doodadSet;
        mapObjDef->nameSet = placement.nameSet;
        mapObjDef->objectGuid = WOWGUID();
        mapObjDef->doodadSetOverrides[0] = 0;
        mapObjDef->doodadSetOverrides[1] = 0;
        mapObjDef->doodadSetOverrides[2] = 0;

        mapObjDef->mat.Identity();
        mapObjDef->mat.d0 = mapObjDef->position.x;
        mapObjDef->mat.d1 = mapObjDef->position.y;
        mapObjDef->mat.d2 = mapObjDef->position.z;
        mapObjDef->mat.RotateAroundZ(rotZ + PI);
        mapObjDef->mat.RotateAroundY(rotY);
        mapObjDef->mat.RotateAroundX(rotX);

        if (placement.scale != 1.0f) {
            mapObjDef->mat.Scale(placement.scale);
        }

        mapObjDef->invMat = mapObjDef->mat.AffineInverse(placement.scale);

        mapObjDef->bbox.b.x = -placement.extents.t.z;
        mapObjDef->bbox.b.y = -placement.extents.t.x;
        mapObjDef->bbox.b.z = placement.extents.b.y;
        mapObjDef->bbox.t.x = -placement.extents.b.z;
        mapObjDef->bbox.t.y = -placement.extents.b.x;
        mapObjDef->bbox.t.z = placement.extents.t.y;

        mapObjDef->sphere.c.x = (mapObjDef->bbox.b.x + mapObjDef->bbox.t.x) * 0.5f;
        mapObjDef->sphere.c.y = (mapObjDef->bbox.t.y + mapObjDef->bbox.b.y) * 0.5f;
        mapObjDef->sphere.c.z = 0.5f * (mapObjDef->bbox.t.z + mapObjDef->bbox.b.z);
        float dz = mapObjDef->bbox.t.z - mapObjDef->sphere.c.z;
        float dy = mapObjDef->bbox.t.y - mapObjDef->sphere.c.y;
        float dx = mapObjDef->bbox.t.x - mapObjDef->sphere.c.x;
        mapObjDef->sphere.r = CMath::sqrt_(dx * dx + dy * dy + dz * dz);

        mapObjDef->lightsArray.m_count = 0;
        char name[sizeof(map.globalBuildingName)];
        SStrCopy(name, map.globalBuildingName, sizeof(name));

        if (placement.file) {
            WorldFileNames::Find(placement.file, "wmo", name, sizeof(name));
        }

        mapObjDef->mapObj = CMapObj::Create(name);
    }

    CMapBaseObjLink* link = CMap::AllocBaseObjLink(mapObjDef);
    link->ref = nullptr;
    CMap::mapObjDefLinkList.LinkToTail(link);
    CMap::bDungeon = 1;
}

void CMap::LoadWdt() {
    SFileImpl* file = nullptr;
    SFileOpenFile(CMap::wdtFilename, &file);

    if (!file) {
        SErrDisplayAppFatal("CMap::LoadWdt() failed %s\n", CMap::wdtFilename);
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);
    const std::unique_ptr<std::byte[]> bytes = std::make_unique_for_overwrite<std::byte[]>(size ? size : 1);
    const bool wasRead = SFileReadFile(file, bytes.get(), size, nullptr, nullptr, 0) != 0;
    SFileCloseFile(file);

    ReadReport report;
    std::unique_ptr<TerrainMap> map;

    if (wasRead) {
        map = ReadTerrainMap(Bytes(bytes.get(), size), report);
    } else {
        report.reason = "the file could not be read";
    }

    // A map that was refused is a map without tiles.
    if (!map) {
        ConsoleWriteA("Map refused: %s: %s", ERROR_COLOR, CMap::wdtFilename, report.reason);
        map = std::make_unique<TerrainMap>();
    }

    CMap::s_map = *map;
    CMap::s_drawsNewer = CMap::s_map.filesByNumber || CWorldParam::cvar_modernStockMaps->m_intValue != 0;
    MapFogs::Load(CMap::mapPath, CMap::mapName);

    if (CMap::s_map.flags & TerrainMap::F_GLOBAL_BUILDING) {
        PlaceGlobalBuilding(CMap::s_map);
    }

    if (CMap::s_map.flags & TerrainMap::F_VERTEX_COLORS) {
        CMapRenderChunk::SetVertexFormat(GxVBF_PNC);
    } else {
        CMapRenderChunk::SetVertexFormat(GxVBF_PN);
    }

    CMap::ValidateShaders();
}

void CMapStaticEntity::SelectUnderwater(CM2Lighting* lighting) {
    if (!(this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_IN_LIQUID)) {
        lighting->m_flags = (lighting->m_flags & ~CM2Lighting::LIQUID_SIDES_MASK) | CM2Lighting::ABOVE_LIQUID;
    } else if (!(this->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_LIQUID_SURFACE_CLIP)) {
        lighting->m_flags = (lighting->m_flags & ~CM2Lighting::LIQUID_SIDES_MASK) | CM2Lighting::BELOW_LIQUID;
    } else {
        float d = -this->liquidHeight;
        lighting->m_flags |= CM2Lighting::LIQUID_SIDES_MASK;
        lighting->m_liquidPlane.n.x = 0.0f;
        lighting->m_liquidPlane.n.y = 0.0f;
        lighting->m_liquidPlane.n.z = 1.0f;
        lighting->m_liquidPlane.d = d;
    }
}

void CMapStaticEntity::AdjustLightmap(const CImVector* color, CImVector* diffuse, CImVector limit, CImVector* ambient, uint8_t maxBrightness) {
    uint8_t brightest;

    if ((color->r > color->g ? color->r : color->g) > color->b) {
        brightest = color->r > color->g ? color->r : color->g;
    } else {
        brightest = color->b;
    }

    if (brightest < 1) {
        brightest = 1;
    }

    *diffuse = *color;

    if (brightest < limit.b) {
        C3Vector rgb(diffuse->r * ONE_OVER_255, diffuse->g * ONE_OVER_255, color->b * ONE_OVER_255);
        C3Vector hsv(0.0f, 0.0f, 0.0f);
        RGBtoHSV(rgb, hsv);
        hsv.z = static_cast<float>(limit.b) / static_cast<float>(brightest) * hsv.z;
        HSVtoRGB(hsv, rgb);
        limit = rgb;
        *diffuse = limit;
    }

    *ambient = *color;

    if (brightest > maxBrightness) {
        int32_t scale = CMath::fint_(static_cast<float>(maxBrightness) * 255.0f / static_cast<float>(brightest) - 0.5f);
        uint8_t r = static_cast<uint8_t>((ambient->r * scale + 255) >> 8);
        uint8_t g = static_cast<uint8_t>((ambient->g * scale + 255) >> 8);
        uint8_t b = static_cast<uint8_t>((ambient->b * scale + 255) >> 8);
        ambient->r = r;
        ambient->g = g;
        ambient->b = b;
    }
}

