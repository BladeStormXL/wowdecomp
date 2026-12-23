#include "game/world/map/CMap.h"
#include "game/world/map/MapDefs.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/base/Handle.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/cmath.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/map/MapLoad.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "engine/graphics/device/Gx.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/gpu-resources/CGxShader.h"

// VERIFY: fedf0bee auto
// OFFSET: 0x007D9A20
void CMap::LoadArea(CMapArea* area) {
    char fileName[256];
    SStrPrintf(fileName, sizeof(fileName), "%s\\%s_%d_%d.adt", CMap::mapPath, CMap::mapName, area->index.x, area->index.y);
    area->Load(fileName);
}

// VERIFY: a0b22da5 auto
// OFFSET: 0x007D9A70
CMapArea* CMap::PrepareArea(int32_t areaIndexX, int32_t areaIndexY) {
    STORM_ASSERT(CMap::m_areaInfo[areaIndexY * 64 + areaIndexX].flags & SMAreaInfo::FLAG_EXISTS); // 12213: "areaInfo[index].flags & SMAreaInfo::FLAG_EXISTS"

    CMapArea* area = CMap::AllocArea();
    CMapBaseObjLink* areaLink = CMap::AllocBaseObjLink(area);
    CMap::areaLinkList.LinkToTail(areaLink);

    area->tileChunkIndex.x = MAP_CHUNKS_PER_AREA_AXIS * areaIndexX;
    area->index.y = areaIndexY;
    area->flags = MAPOBJ_FLAG_NONE;
    area->index.x = areaIndexX;
    area->tileChunkIndex.y = MAP_CHUNKS_PER_AREA_AXIS * areaIndexY;

    area->topLeft2.x = HALF_WORLD_SIZE - area->tileChunkIndex.y * 33.333332f;
    area->bounds.t.x = area->topLeft2.x;
    area->topLeft2.y = area->tileChunkIndex.x * -33.333332f + HALF_WORLD_SIZE;
    area->bounds.t.y = area->topLeft2.y;
    area->bounds.b.x = area->topLeft2.x - MD_AREA_POLY_SIZE;
    area->bounds.b.y = area->topLeft2.y - MD_AREA_POLY_SIZE;

    int32_t index = CMap::GetAreaIndex(areaIndexX, areaIndexY);
    // 12213: "CMap::m_areaTable[index] == __null"
    STORM_ASSERT(CMap::m_areaTable[index] == nullptr);
    CMap::m_areaTable[index] = area;

    return area;
}
