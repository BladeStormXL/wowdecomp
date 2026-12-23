#ifndef WOW_SOURCE_WORLDCLIENT_SORTTABLE_H
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/terrain/MapLowDetail.h"
#define WOW_SOURCE_WORLDCLIENT_SORTTABLE_H

#include <cstddef>
#include <cstdint>
#include "engine/math/c4vector.h"
#include "engine/storm/stpl.h"
#include "game/world/World.h"
#include "game/world/terrain/MapRenderChunk.h"

class CDetailDoodadInst;

// The visRenderChunkList row CWorldScene::RenderChunksZoneDebug draws (debugZones); rows 0..4 are
// the layer count and columns the shader variant, filled by CWorldScene::CullChunks.
static const uint32_t ZONE_DEBUG_RENDER_LIST = 5;

class CSortTable {
    public:
    CSortEntry table [64];
    C4Vector bucketPlanes [64];
    TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup> > moveableMapObjDefGroupList;
    TSList<CDetailDoodadInst, TSGetExplicitLink<CDetailDoodadInst> > visDetailDoodadList;
    TSExplicitList<CMapRenderChunk, offsetof(CMapRenderChunk, m_renderChunkLink)> visRenderChunkList [6][4];
    TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup> > visMapObjDefGroupList;
    TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup> > visMapObjDefGroupLiquidList;
    TSList<CMapEntity, TSGetExplicitLink<CMapEntity> > nonVisEntityList;
    TSList<CWorldOccluder, TSGetExplicitLink<CWorldOccluder> > visOccluderList;
    TSList<CMapAreaLow, TSGetExplicitLink<CMapAreaLow> > visLowDetailAreaList;
    TSList<CMapObjDef, TSGetExplicitLink<CMapObjDef> > visLowDetailMapObjDefList;

    CSortTable();
    void Clear();
#if defined(WOWDECOMP_ASSERTIONS)
    void AssertEmpty();
#endif
    void BuildPlanes(const C3Vector& dir, const C3Vector& origin);
};

#endif
