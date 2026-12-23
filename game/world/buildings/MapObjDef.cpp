#include "game/world/buildings/BuildingData.h"
#include "game/world/buildings/MapObjDef.h"
#include "engine/storm/storm.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/map/CMap.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/World.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/map/Types.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/models/M2Model.h"
#include "game/world/map/MapLoad.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "game/world/visibility/WorldScene.h"
#include <new>
#include "engine/base/Handle.h"
#include "engine/graphics/util/GxuScene.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CiRect.h"
#include "game/data/db/DBClient.h"
#include "game/world/Barrier.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/liquid/LiquidWaveManager.h"
#include "game/world/liquid/LiquidGeomFactories.h"
#include "game/world/liquid/LiquidEnvironment.h"
#include "game/world/visibility/WorldView.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/World.h"
#include "game/world/map/MapDefs.h"
#include <cfloat>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include "engine/blizzard-core/streaming/Streaming.h"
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
#include "engine/models/M2Cache.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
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
#include "game/world/queries/AaBsp.h"
#include "game/app/Client.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/WMOAreaTableRec.h"
#include "game/app/LoadingScreen.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/camera/Camera.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/buildings/CPortalView.h"
#include "game/world/buildings/ClipInfo.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/time/FrameTime.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/map/MapEntity.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/liquid/Particulate.h"
#include "game/world/shadows/ShadowQuery.h"
#include "game/world/visibility/SortTable.h"
#include "game/world/WorldParam.h"
#include "game/world/Zones.h"
#include "game/ui/map/MinimapFrame.h"
#include <malloc.h>
#include <cstdio>
#include "engine/console/IConsole.h"
#ifdef WOWDECOMP_DEBUG_FEATURES
#include "game/app/DebugFeatures.h"
#endif
#include <cstring>
#include "game/entities/objects/Object_C.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/world/buildings/CMapObj.h"
#include "engine/math/Color.h"
#include "game/world/queries/PolyClipper.h"
#include "engine/memory/CDataAllocator.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/blizzard-core/mpq/SFile.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxLight.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/geometry/C3Segment.h"
#include "engine/math/NTempest.h"
#include "game/world/lighting/DayNight.h"
#include "game/ui/framework/GameUI.h"
#include "game/world/map/CMap.h"
#include "game/entities/units/Types.h"
#include "game/world/lighting/WorldLightingConstants.h"
#include <malloc.h>
#include "engine/base/Status.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/platform/Processor.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/C34Matrix.h"
#include "game/world/map/FVBBList.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/liquid/MapChunkLiquid.h"
#include "game/world/liquid/WaterRipple.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "game/data/records/TerrainTypeRec.h"

// VERIFY: 18be6c93 auto
// OFFSET: 0x007B3990
bool CMapObjDef::TestAABox(C3Vector& start, C3Vector& end) {
    return CWorldMath::VectorIntersectAABox2(this->bbox, start, end);
}

// VERIFY: 31d2020e auto
// OFFSET: 0x007B3A10
void CMapObjDef::CullMapObjDefGroupFromExterior(CMapObjDefGroup* mapObjDefGroup, CRect* rect, uint32_t skipOcclusion) {
    CMapObj::SetGroupRenderCallback(CWorldScene::AddMapObjDefGroupToSortTable, this);
    CWorldScene::s_curMapObjDef = this;
    CWorldScene::FrustumPush();
    CWorldScene::FrustumSet(CWorldScene::s_frustumCorners, *rect);

    uint32_t groupFlags = this->mapObj->GetGroupFlags(mapObjDefGroup->groupNum);

    if (!CWorldScene::FrustumCull(&mapObjDefGroup->aaBox) && (skipOcclusion || !CWorldOcclusion::QueryBuffer(&mapObjDefGroup->aaBox, CWorldOcclusion::QUERY_FLAG_UNKNOWN_1))) {
#ifdef WOWDECOMP_DEBUG_FEATURES
        // Debug features: with portal culling off (CWorld::NoPortalCulling) each group draws on its own, not
        // through its portals, an interior one with the interior fog as RenderThruPortals gives it.
        if (CWorld::NoPortalCulling()) {
            const int32_t wasInterior = s_curGroupIsInterior;
            s_curGroupIsInterior = !(groupFlags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK);
            this->mapObj->InvokeRenderCallback(mapObjDefGroup->groupNum);
            s_curGroupIsInterior = wasInterior;
            CWorldScene::FrustumPop();
            return;
        }
#endif

        if (groupFlags & BuildingGroup::F_ALWAYS_DRAW) {
            this->mapObj->InvokeRenderCallback(mapObjDefGroup->groupNum);
            CWorldScene::FrustumPop();
            return;
        }

        if (groupFlags & BuildingGroup::F_EXTERIOR) {
            CRect ndcRect;
            ndcRect.minY = rect->minY * 2.0f - 1.0f;
            ndcRect.minX = rect->minX * 2.0f - 1.0f;
            ndcRect.maxY = rect->maxY * 2.0f - 1.0f;
            ndcRect.maxX = 2.0f * rect->maxX - 1.0f;
            this->mapObj->RenderThruPortalsExterior(this->mat, this->invMat, CWorldScene::s_activeWorldView, CWorldScene::camTarget, ndcRect, mapObjDefGroup->groupNum);
        }
    }

    CWorldScene::FrustumPop();
}

// VERIFY: 6c8ec1cb auto
// OFFSET: 0x007B3B20
void CMapObjDef::RenderWithCallback(const TSGrowableArray<uint32_t>& inGroups) {
    STORM_ASSERT(inGroups.Count() != 0);

    CMapObj::SetGroupRenderCallback(reinterpret_cast<RENDER_CALLBACK>(CWorldScene::AddMapObjDefGroupToSortTable), this);
    CWorldScene::s_curMapObjDef = this;
    this->mapObj->RenderInterior(this->mat, this->invMat, CWorldScene::s_activeWorldView, CWorldScene::camTarget, inGroups);
}

// VERIFY: 62f4837e auto
// OFFSET: 0x007B3DE0
CMapObjDefGroup::CMapObjDefGroup() {
    this->sphere.r = 0.0f;
    this->ambientColor = 0;
    this->doodadDefLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->entityLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->lightLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->unkLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->AddType(CMapBaseObj::Type_MapObjDefGroup);
    this->flags = static_cast<MapObjFlag>(this->flags | MAPOBJ_FLAG_UNPLACED);
    this->groupNum = -1;
    this->unkFlags = -1;
    this->unused_0058 = 0;
    this->unused_0064 = 0;
    this->subzoneName = nullptr;
    this->liquidInstance = nullptr;
}

// VERIFY: 7ed1c1b6 manual
// OFFSET: 0x007B3F30
void CMapObjDefGroup::SelectLights(CM2Lighting* lighting) {
    lighting->AddLight(&CMap::s_mapLight->light);

    if (CWorld::farFog > this->distanceToCamera) {
        if (this->flags & MAPOBJ_FLAG_UNPLACED) {
            this->flags = static_cast<MapObjFlag>(this->flags & ~MAPOBJ_FLAG_UNPLACED);
        }

        for (CMapBaseObjLink* link = this->lightLinkList.Head(); link; link = this->lightLinkList.Next(link)) {
            CMapLight* light = static_cast<CMapLight*>(link->owner);

            if (light->light.m_visible && !light->excludeFromMapObjLighting) {
                lighting->AddLight(&light->light);
            }
        }
    }

    DayNight::DNInfo* dayNight = DayNight::GetInfo();

    if (this->flags & MAPOBJ_FLAG_INT_FOG) {
        lighting->SetFog(C3Vector(dayNight->fogInterior.color), dayNight->fogInterior.start, dayNight->fogInterior.end, dayNight->fogInterior.density);
    } else {
        lighting->SetFog(C3Vector(dayNight->fog.color), dayNight->fog.start, dayNight->fog.end, dayNight->fog.density);
    }
}

// VERIFY: 468f4c9b manual
// OFFSET: 0x007B4090
void CMapObjDefGroup::UpdateLights() {
    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        link->owner->flags = static_cast<MapObjFlag>(link->owner->flags | MAPOBJ_FLAG_UNPLACED);
    }

    for (CMapBaseObjLink* link = this->entityLinkList.Head(); link; link = this->entityLinkList.Next(link)) {
        link->owner->flags = static_cast<MapObjFlag>(link->owner->flags | MAPOBJ_FLAG_UNPLACED);
    }
}

// VERIFY: 05a4df33 manual
// OFFSET: 0x007B4350
CMapObjDef::CMapObjDef() {
    this->sphere.c = C3Vector();
    this->sphere.r = 0.0f;
    this->argbColor = 0;
    this->nameId = 0;
    this->mapObj = nullptr;
    this->unused_00F8 = 0;
    this->AddType(CMapBaseObj::Type_MapObjDef);
    this->doodadSet = 0;
    this->nameSet = 0;
    this->unused_0108 = 0;
    this->objectGuid = WOWGUID();
    this->unkFlags = 0xFFFF;
}

// VERIFY: 3855c196 manual
// OFFSET: [0x007B4500, 0x007B47C0]
CMapObjDef::~CMapObjDef() {
    STORM_ASSERT(m_refCount == 0);
    STORM_ASSERT(m_visLink.IsLinked() == 0);
}

// VERIFY: 3113f3c8 manual
// OFFSET: 0x007B39B0
int32_t CMapObjDef::GetGroundType(uint32_t groupNum, uint32_t faceIndex) {
    CMapObjGroup* group = this->mapObj->GetGroup(groupNum, 0);

    if (group && faceIndex < group->data->faces.Count()) {
        // A face that is only there to collide has no material, and so no ground type.
        uint16_t material = group->data->faces.material[faceIndex];

        if (material < this->mapObj->root->materials.size()) {
            return this->mapObj->root->materials[material].groundType;
        }
    }

    return -1;
}

// VERIFY: 70a9844c manual
// OFFSET: 0x007B41F0
void CMapObjDefGroup::SetSequenceFinishedCallback(M2SequenceCallback callback, uint64_t param, uint16_t doodadSet) {
    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        CMapDoodadDef* doodadDef = static_cast<CMapDoodadDef*>(link->owner);

        if (doodadSet && !doodadDef->wmoSpecialDoodadSet) {
            break;
        }

        if (doodadDef->model && doodadDef->wmoSpecialDoodadSet == doodadSet) {
            doodadDef->model->SetSequenceCallback(callback, param);
        }
    }
}

// VERIFY: 5ecf6841 manual
// OFFSET: 0x007B4640
void CMapObjDef::SetSequenceFinishedCallback(M2SequenceCallback callback, uint64_t param, uint16_t doodadSet) {
    for (CMapBaseObjLink* link = this->groupLinkList.Head(); link; link = this->groupLinkList.Next(link)) {
        static_cast<CMapObjDefGroup*>(link->owner)->SetSequenceFinishedCallback(callback, param, doodadSet);
    }
}

// VERIFY: 8b83ad81 manual
// OFFSET: 0x007B4270
void CMapObjDefGroup::SetEventCallback(M2EventCallback callback, uint64_t param, uint16_t doodadSet) {
    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        CMapDoodadDef* doodadDef = static_cast<CMapDoodadDef*>(link->owner);

        if (doodadSet && !doodadDef->wmoSpecialDoodadSet) {
            break;
        }

        if (doodadDef->model && doodadDef->wmoSpecialDoodadSet == doodadSet) {
            doodadDef->model->SetEventCallback(callback, param);
        }
    }
}

// VERIFY: 04ab0ef9 manual
// OFFSET: 0x007B42F0
bool CMapObjDefGroup::IsAllLoaded() {
    if (!(this->flags & MAPOBJ_FLAG_REFS_CREATED)) {
        return false;
    }

    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        CMapStaticEntity* doodadDef = static_cast<CMapStaticEntity*>(link->owner);

        if (doodadDef->model && !(doodadDef->flags & MAPOBJ_FLAG_PREPARED)) {
            if (SFile::IsStreamingMode()) {
                doodadDef->model->LinkToAsyncHead(1);
            }

            return false;
        }
    }

    return true;
}

// VERIFY: 918f4e3d manual
// OFFSET: 0x007B46A0
void CMapObjDef::SetEventCallback(M2EventCallback callback, uint64_t param, uint16_t doodadSet) {
    for (CMapBaseObjLink* link = this->groupLinkList.Head(); link; link = this->groupLinkList.Next(link)) {
        static_cast<CMapObjDefGroup*>(link->owner)->SetEventCallback(callback, param, doodadSet);
    }
}

// VERIFY: c4f26801 manual
// OFFSET: 0x007B4760
bool CMapObjDef::IsAllLoaded() {
    if (!(this->flags & MAPOBJ_FLAG_PREPARED)) {
        return false;
    }

    if (!(this->flags & MAPOBJ_FLAG_ALL_LOADED)) {
        for (CMapBaseObjLink* link = this->groupLinkList.Head(); link; link = this->groupLinkList.Next(link)) {
            if (!static_cast<CMapObjDefGroup*>(link->owner)->IsAllLoaded()) {
                return false;
            }
        }

        this->flags = static_cast<MapObjFlag>(this->flags | MAPOBJ_FLAG_ALL_LOADED);
    }

    return true;
}

// VERIFY: 18569df0 manual
// OFFSET: 0x007B40F0
void CMapObjDefGroup::Update(const C44Matrix& newMat) {
    this->flags = static_cast<MapObjFlag>(this->flags | MAPOBJ_FLAG_UNPLACED);

    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        static_cast<CMapDoodadDef*>(link->owner)->Update(newMat);
    }

    for (CMapBaseObjLink* link = this->entityLinkList.Head(); link; link = this->entityLinkList.Next(link)) {
        link->owner->flags = static_cast<MapObjFlag>(link->owner->flags | MAPOBJ_FLAG_UNPLACED);
    }
}

// VERIFY: 5e0dde28 manual
// OFFSET: 0x007B4170
void CMapObjDefGroup::SetSequence(uint32_t sequence, int32_t unknown3, uint16_t doodadSet) {
    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        CMapDoodadDef* doodadDef = static_cast<CMapDoodadDef*>(link->owner);

        if (doodadSet && !doodadDef->wmoSpecialDoodadSet) {
            break;
        }

        if (doodadDef->model && doodadDef->wmoSpecialDoodadSet == doodadSet) {
            doodadDef->model->SetBoneSequence(M2_KEY_BONE_NONE, sequence, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
        }
    }
}

// VERIFY: b408ed84 manual
// OFFSET: 0x007B45F0
void CMapObjDef::SetSequence(uint32_t sequence, int32_t unknown3, uint16_t doodadSet) {
    for (CMapBaseObjLink* link = this->groupLinkList.Head(); link; link = this->groupLinkList.Next(link)) {
        static_cast<CMapObjDefGroup*>(link->owner)->SetSequence(sequence, unknown3, doodadSet);
    }
}

// VERIFY: 3c60fcab manual
// OFFSET: [0x007B3BE0, 0x007B3F00]
CMapObjDefGroup::~CMapObjDefGroup() {
    STORM_ASSERT(entityLinkList.Head() == nullptr); // 12213: "entityLinkList.Head() == __null"
    STORM_ASSERT(tableLink.IsLinked() == 0);
    STORM_ASSERT(visLink.IsLinked() == 0);

    if (this->liquidInstance) {
        this->liquidInstance->Release();
        this->liquidInstance = nullptr;
    }
}

// VERIFY: d684d55b manual
// OFFSET: 0x007B4700
bool CMapObjDef::IsAllDrawable() {
    if (!this->mapObj->IsAllDrawable()) {
        return false;
    }

    for (CMapBaseObjLink* link = this->groupLinkList.Head(); link; link = this->groupLinkList.Next(link)) {
        if (!static_cast<CMapObjDefGroup*>(link->owner)->IsAllLoaded()) {
            return false;
        }
    }

    return true;
}
