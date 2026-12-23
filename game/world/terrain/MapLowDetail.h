#ifndef WOW_SOURCE_WORLDCLIENT_MAPLOWDETAIL_H
#define WOW_SOURCE_WORLDCLIENT_MAPLOWDETAIL_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/C2iVector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "game/world/map/FVBBList.h"
#include "game/world/map/MapDefs.h"

class CMapObjDef;
struct SMMapObjDef;

class CMapAreaLow {
    public:
    enum FLAGS : uint32_t {
        NONE = 0x0,
        // Never set in this client; when set, the shared full-grid index buffer is not used.
        UNKNOWN_1 = 0x1,
    };

    uint32_t objectIndex;
    CAaBox bbox;
    CAaSphere sphere;
    C3Vector topLeft;
    C2iVector index;
    uint32_t indexCount;
    const int16_t* heights;
    const uint16_t* holes;
    TSLink<CMapAreaLow> horizonLink;
    FVBBList::Block* block;
    uint32_t flags;

    CMapAreaLow();
};

class CMapAreaLowHeap {
    public:
    uint32_t m_heapId;

    void Delete(CMapAreaLow* areaLow);
};

class CMapLowDetail {
    private:
    char* m_data;
    char* m_mapObjNames;
    const uint32_t* m_mapObjNameOffsets;
    SMMapObjDef* m_mapObjDefs;
    uint32_t m_mapObjDefCount;
    const uint32_t* m_areaOffsets;
    CMapAreaLow* m_areaTable [MAP_AREA_COUNT];
    TSGrowableArray<CMapObjDef*> m_mapObjDefList;

    public:
    CMapLowDetail();
#if defined(WOWDECOMP_ASSERTIONS)
    ~CMapLowDetail();
#endif
    void CullHorizonAreas(const C3Vector* pos);
    void Load(const char* mapPath, const char* mapName);
    void Purge();
    void Unload();
};

#endif
