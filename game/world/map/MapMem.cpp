#include "game/world/map/MapMem.h"
#ifdef WOWDECOMP_DEBUG_FEATURES
#include "game/app/DebugFeatures.h"
#endif
#include "game/world/terrain/CMapArea.h"
#include "game/world/shadows/ShadowMaps.h"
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
#include "engine/models/M2Model.h"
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
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/map/FVBBList.h"
#include "game/world/time/FrameTime.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/liquid/MapChunkLiquid.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/map/MapEntity.h"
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

// VERIFY: bffb685d manual
// OFFSET: 0x007BFE40
void* CMapArea::AllocAsyncLoadBuffer(int32_t fileSize) {
    return SMemAlloc(fileSize, __FILE__, __LINE__, 0);
}

// VERIFY: 6c2669fd manual
// OFFSET: 0x007BFE60
void CMapArea::FreeAsyncLoadBuffer(void* buffer, int32_t size) {
    SMemFree(buffer, __FILE__, __LINE__, 0);
}

// VERIFY: 8cfa8101 manual
// OFFSET: 0x007C00A0
void CMap::FreeArea(CMapArea* area) {
    STORM_ASSERT(area);

    STORM_ASSERT(area->m_parentLinkList.Head() == NULL);
    STORM_ASSERT(area->chunkLinkList.Head() == NULL);
    STORM_ASSERT(area->m_textures.Count() == 0);

    area->lameAssLink.Unlink();
    area->~CMapArea();
    ObjectFree(*CMap::areaHeap, area->memHandle);
}

// VERIFY: 53440967 manual
// OFFSET: 0x007C0110
void CMap::FreeAreaMed(CMapAreaMed* areaMed) {
    STORM_ASSERT(areaMed);

    areaMed->lameAssLink.Unlink();
    areaMed->~CMapAreaMed();
    ObjectFree(*CMap::areaMedHeap, areaMed->memHandle);
}

// VERIFY: 27b1c9a8 manual
// OFFSET: 0x007C0180
void CMap::FreeChunk(CMapChunk* chunk) {
    STORM_ASSERT(chunk);

    STORM_ASSERT(chunk->m_parentLinkList.Head() == NULL);
    STORM_ASSERT(chunk->doodadDefLinkList.Head() == NULL);
    STORM_ASSERT(chunk->mapObjDefLinkList.Head() == NULL);
    STORM_ASSERT(chunk->entityLinkList.Head() == NULL);
    STORM_ASSERT(chunk->detailDoodadInst == NULL);
    STORM_ASSERT(chunk->m_renderChunk == NULL);

    chunk->lameAssLink.Unlink();
    chunk->~CMapChunk();
    ObjectFree(*CMap::chunkHeap, chunk->memHandle);
}

// VERIFY: d1b91d2a auto
// OFFSET: 0x007C01F0
CMapDoodadDef* CMap::AllocDoodadDef() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::doodadDefHeap, &memHandle, &object, false)) {
        return nullptr;
    }

    CMapDoodadDef* doodadDef = new (object) CMapDoodadDef();
    doodadDef->memHandle = memHandle;

    return doodadDef;
}

// VERIFY: ef01a812 manual
// OFFSET: 0x007C0240
void CMap::FreeDoodadDef(CMapDoodadDef* doodadDef) {
    STORM_ASSERT(doodadDef);

    SI2::StopSound(&doodadDef->soundKitObject, 0, -1.0f, 1);
    STORM_ASSERT(doodadDef->m_parentLinkList.Head() == NULL);
    STORM_ASSERT(doodadDef->model == NULL);

    doodadDef->lameAssLink.Unlink();
    CMap::doodadDefHash.Unlink(doodadDef);
    CShadowMaps::OnDoodadDefFree(doodadDef);
    uint32_t* heap = CMap::doodadDefHeap;
    doodadDef->~CMapDoodadDef();
    ObjectFree(*heap, doodadDef->memHandle);
}

// VERIFY: d7c82155 manual
// OFFSET: 0x007C02D0
void CMap::FreeEntity(CMapEntity* entity) {
    STORM_ASSERT(entity);

    STORM_ASSERT(entity->m_parentLinkList.Head() == NULL);

    CWorldScene::ForgetEntity(entity);
    entity->lameAssLink.Unlink();
    entity->~CMapEntity();
    ObjectFree(*CMap::entityHeap, entity->memHandle);
}

// VERIFY: 56cb0afe auto
// OFFSET: 0x007C0340
void CMap::FreeLight(CMapLight* light) {
    STORM_ASSERT(light);
    STORM_ASSERT(light->m_parentLinkList.Head() == NULL);

    light->~CMapLight();
    ObjectFree(*CMap::lightHeap, light->memHandle);
}

// VERIFY: eeef95f1 manual
// OFFSET: 0x007C0370
void CMap::FreeMapObjDefGroup(CMapObjDefGroup* mapObjDefGroup) {
    STORM_ASSERT(mapObjDefGroup);
    STORM_ASSERT(mapObjDefGroup->GetRefCount() == 0);

    STORM_ASSERT(mapObjDefGroup->m_parentLinkList.Head() == NULL);
    STORM_ASSERT(mapObjDefGroup->doodadDefLinkList.Head() == NULL);
    STORM_ASSERT(mapObjDefGroup->entityLinkList.Head() == NULL);
    STORM_ASSERT(mapObjDefGroup->lightLinkList.Head() == NULL);

    mapObjDefGroup->lameAssLink.Unlink();
    mapObjDefGroup->~CMapObjDefGroup();
    ObjectFree(*CMap::mapObjDefGroupHeap, mapObjDefGroup->memHandle);
}

// VERIFY: fe23a5b5 auto
// OFFSET: 0x007C03E0
CMapObjDef* CMap::AllocMapObjDef() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::mapObjDefHeap, &memHandle, &object, false)) {
        return nullptr;
    }

    CMapObjDef* mapObjDef = new (object) CMapObjDef();
    mapObjDef->memHandle = memHandle;

    return mapObjDef;
}

// VERIFY: eb574028 manual
// OFFSET: 0x007C0430
void CMap::FreeMapObjDef(CMapObjDef* mapObjDef) {
    STORM_ASSERT(mapObjDef);

    STORM_ASSERT(mapObjDef->m_parentLinkList.Head() == NULL);
    STORM_ASSERT(mapObjDef->groupLinkList.Head() == NULL);

    mapObjDef->lameAssLink.Unlink();
    CShadowMaps::OnMapObjDefFree(mapObjDef);
    CMap::mapObjDefHash.Unlink(mapObjDef);
    uint32_t* heap = CMap::mapObjDefHeap;
    mapObjDef->~CMapObjDef();
    ObjectFree(*heap, mapObjDef->memHandle);
}

// VERIFY: 37cad926 manual
// OFFSET: 0x007C04A0
void CMap::FreeChunkLiquid(CChunkLiquid* chunkLiquid) {
    STORM_ASSERT(chunkLiquid);

    chunkLiquid->link.Unlink();
    chunkLiquid->~CChunkLiquid();
    ObjectFree(*CMap::chunkLiquidHeap, chunkLiquid->objectIndex);
}

// VERIFY: 03529b4c manual
// OFFSET: 0x007C0500
CMapRenderChunk* CMap::AllocRenderChunk() {
    CMapRenderChunk* renderChunk = CMap::s_mapRenderChunkFreeList.Head();

    if (!renderChunk) {
        renderChunk = CMap::s_mapRenderChunkFreeList.NewNode(TSLIST_LINK_BEFORE, 0, 0);
        renderChunk->m_renderChunkLink.Unlink();
        return renderChunk;
    }

    renderChunk->m_renderChunkLink.Unlink();
    new (renderChunk) CMapRenderChunk();

    return renderChunk;
}

// VERIFY: 8d425b50 manual
// OFFSET: 0x007C0610
void CMap::FreeRenderChunk(CMapRenderChunk* renderChunk) {
    STORM_ASSERT(renderChunk);

    renderChunk->m_renderChunkLink.Unlink();
    renderChunk->~CMapRenderChunk();
    CMap::s_mapRenderChunkFreeList.LinkToHead(renderChunk);
}

// VERIFY: d11dd1c9 auto
// OFFSET: 0x007C0670
CMapEntity* CMap::AllocEntity(int32_t linkToHead) {
    uint32_t memHandle;
    void* object = nullptr;
    CMapEntity* entity;

    if (ObjectAlloc(*CMap::entityHeap, &memHandle, &object, false)) {
        entity = new (object) CMapEntity();
        entity->memHandle = memHandle;
#ifdef WOWDECOMP_DEBUG_FEATURES
        EntityFrameTraceCreated(entity);
#endif
    } else {
        entity = nullptr;
    }

    if (linkToHead) {
        CMap::entityList.LinkToHead(entity);
    } else {
        CMap::entityList.LinkToTail(entity);
    }

    return entity;
}

// VERIFY: 3adb704b manual
// OFFSET: 0x007C0750
CMapBaseObjLink* CMap::AllocBaseObjLink(CMapBaseObj* owner) {
    STORM_ASSERT(owner);

    uint32_t memHandle;
    void* object = nullptr;
    CMapBaseObjLink* link;

    if (ObjectAlloc(*CMap::baseObjLinkHeap, &memHandle, &object, false)) {
        link = new (object) CMapBaseObjLink;
        link->objectIndex = memHandle;
    } else {
        link = nullptr;
    }

    owner->m_refCount++;
    link->owner = owner;
    link->ref = nullptr;
    owner->m_parentLinkList.LinkToTail(link);

    return link;
}

// VERIFY: a8354093 auto
// OFFSET: 0x007C07C0
CMapArea* CMap::AllocArea() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::areaHeap, &memHandle, &object, false)) {
        CMap::areaList.LinkToTail(nullptr);
        return nullptr;
    }

    CMapArea* area = new (object) CMapArea();
    area->memHandle = memHandle;
    CMap::areaList.LinkToTail(area);

    return area;
}

// VERIFY: 2acaa66b auto
// OFFSET: 0x007C0830
CMapChunk* CMap::AllocMapChunk() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::chunkHeap, &memHandle, &object, false)) {
        CMap::chunkList.LinkToTail(nullptr);
        return nullptr;
    }

    CMapChunk* chunk = new (object) CMapChunk();
    chunk->memHandle = memHandle;
    CMap::chunkList.LinkToTail(chunk);

    return chunk;
}

// VERIFY: 430261e3 auto
// OFFSET: 0x007C08A0
CMapLight* CMap::AllocLight() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::lightHeap, &memHandle, &object, false)) {
        CMap::lightList.LinkToTail(nullptr);
        return nullptr;
    }

    CMapLight* light = new (object) CMapLight();
    light->memHandle = memHandle;
    CMap::lightList.LinkToTail(light);

    return light;
}

// VERIFY: 7128fd21 auto
// OFFSET: 0x007C0910
CMapObjDefGroup* CMap::AllocMapObjDefGroup() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::mapObjDefGroupHeap, &memHandle, &object, false)) {
        CMap::mapObjDefGroupList.LinkToTail(nullptr);
        return nullptr;
    }

    CMapObjDefGroup* group = new (object) CMapObjDefGroup();
    group->memHandle = memHandle;
    CMap::mapObjDefGroupList.LinkToTail(group);

    return group;
}

// VERIFY: ecff775f auto
// OFFSET: 0x007C0980
CChunkLiquid* CMap::AllocChunkLiquid() {
    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*CMap::chunkLiquidHeap, &memHandle, &object, false)) {
        CMap::chunkLiquidList.LinkToTail(nullptr);
        return nullptr;
    }

    CChunkLiquid* liquid = new (object) CChunkLiquid();
    liquid->objectIndex = memHandle;
    CMap::chunkLiquidList.LinkToTail(liquid);

    return liquid;
}

// VERIFY: c9309208 manual
// OFFSET: 0x007C09F0
void CMap::FreeBaseObjLink(CMapBaseObjLink* link) {
    STORM_ASSERT(link);

    link->ownerLink.Unlink();
    link->refLink.Unlink();
    CMapBaseObj* owner = link->owner;
    STORM_ASSERT(owner);
    owner->m_refCount--;
    link->ref = nullptr;
    link->owner = nullptr;
    link->~CMapBaseObjLink();
    ObjectFree(*CMap::baseObjLinkHeap, link->objectIndex);
}
