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
#include "game/world/terrain/CMapArea.h"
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

// VERIFY: 331b297f manual
// OFFSET: 0x007C3830
void CMap::Unload() {
    CWorldScene::ResetEntitySets();
    CMap::PurgeMaps();
    CMap::s_lowDetail.Unload();

    for (CMapBaseObjLink* link = CMap::mapObjDefLinkList.Head(); link;) {
        CMapBaseObjLink* next = CMap::mapObjDefLinkList.Next(link);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(link->owner);
        CMap::FreeBaseObjLink(link);
        CMap::PurgeMapObjDef(mapObjDef);
        link = next;
    }

    for (CMapBaseObjLink* link = CMap::doodadDefLinkList.Head(); link;) {
        CMapBaseObjLink* next = CMap::doodadDefLinkList.Next(link);
        CMapBaseObj* owner = link->owner;
        CMap::FreeBaseObjLink(link);

        if (!(owner->GetType() & CMapBaseObj::Type_UserCreated)) {
            CMapDoodadDef::Purge(static_cast<CMapDoodadDef*>(owner));
        }

        link = next;
    }

    CDestructibleProxy* proxy = CMap::destructibleProxies.Head();

    while (!CMap::destructibleProxies.IsEnd(proxy)) {
        CDestructibleProxy* next = CMap::destructibleProxies.RawNext(proxy);

        if (proxy->m_uniqueId) {
            CMap::destructibleProxies.UnlinkNode(proxy);
            CMap::destructibleProxies.DeleteNode(proxy);
        }

        proxy = next;
    }

    CMap::destructibleProxies.Clear();

    STORM_ASSERT(mapChunkUpdateList.Head() == nullptr); // 12213: "mapChunkUpdateList.Head() == __null"
    STORM_ASSERT(mapRenderChunkUpdateList.Head() == nullptr); // 12213: "mapRenderChunkUpdateList.Head() == __null"
    STORM_ASSERT(mapChunkLiquidUpdateList.Head() == nullptr); // 12213: "mapChunkLiquidUpdateList.Head() == __null"
    STORM_ASSERT(mapDetailDoodadUpdateList.Head() == nullptr); // 12213: "mapDetailDoodadUpdateList.Head() == __null"
    STORM_ASSERT(doodadDefLinkList.Head() == nullptr); // 12213: "doodadDefLinkList.Head() == __null"
    STORM_ASSERT(mapObjDefLinkList.Head() == nullptr); // 12213: "mapObjDefLinkList.Head() == __null"
    STORM_ASSERT(doodadDefHash.Head() == nullptr); // 12213: "doodadDefHash.Head() == __null"
    STORM_ASSERT(mapObjDefHash.Head() == nullptr); // 12213: "mapObjDefHash.Head() == __null"

    CMapObj::ClearCache(1);
    World::s_m2Scene->PurgeModelCache();
    CMap::ClearAllFootprints();
    CDetailDoodad::FreeGxBufMat();
    CMapRenderChunk::Destroy();
    CMapObj::DestroyPools();
    TextureGxCacheFlush();
    DayNight::UnloadMap();
    CMap::DestroyLight(CMap::s_mapLight);
    CMap::FreeAllChunkLiquids();
    CMap::bActive = 0;
    CMap::bDungeon = 0;
    CMap::enableChunkBatching = 0;
    char path[260];
    SStrCopy(path, CMap::wdtFilename, STORM_MAX_STR);
    char* ext = strrchr(path, '.');
    STORM_ASSERT(ext);
    SStrCopy(ext, ".tex", STORM_MAX_STR);
    TextureUnloadBlob(path);
}
