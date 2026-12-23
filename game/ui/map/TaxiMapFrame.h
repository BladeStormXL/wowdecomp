#ifndef WOW_SOURCE_UI_TAXIMAPFRAME_H
#define WOW_SOURCE_UI_TAXIMAPFRAME_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"
#include "engine/services/Types.h"

class TaxiNodesRec;
class TaxiPathNodeRec;
class TaxiPathRec;
struct lua_State;

class TaxiWaypoint {
    public:
    TaxiNodesRec* m_rec;
    float m_x;
    float m_y;
    uint8_t m_noDirectPath;
    uint8_t m_reachable;
    uint8_t unused_000E[2];
    int32_t m_costs[5];
    uint32_t* m_piPath;
    uint32_t m_numHops;
    float m_distance;
};

struct TAXIPATHNODESCLIENT : public TSHashObject<TAXIPATHNODESCLIENT, HASHKEY_NONE> {
    TaxiPathNodeRec* m_firstNode;
    int32_t m_numNodes;
};

struct TAXILINE {
    TaxiNodesRec* src;
    TaxiNodesRec* dest;
};

struct TAXIROUTELINE {
    C3Vector m_src;
    C3Vector m_dest;
};

// 3.3.5 typeid names: CGTaxiMap::m_routeLines is a TSFixedArray<RouteLines> and the
// node-to-node path table a TSFixedArray<TaxiPathCost>; each element is 16 bytes
// holding one array (member names inferred).
class RouteLines {
    public:
    TSGrowableArray<TAXIROUTELINE> m_lines;
};

class TaxiPathCost {
    public:
    TSGrowableArray<const TaxiPathRec*> m_paths;
};

class CGTaxiMap {
    public:
    static void CloseMap();
    static void LeaveWorld();
    static HTEXTURE m_mapTexture;
    static TSFixedArray<RouteLines> m_routeLines;
    static WOWGUID m_unit;
    static uint32_t m_maxNodeID;
    static uint32_t m_nodeMaskSize;
    static void InitializeGame();
    static void ShutdownGame();
    static void RegisterScriptFunctions();
    static void UnregisterScriptFunctions();
    static void SetupMap(const WOWGUID& unit, int32_t node, const uint64_t* nodeMask);
    static void TaxiNodeSetCurrent(uint32_t index);
    static void TakeTaxiNode(uint32_t index);
    static const char* TaxiNodeType(uint32_t index);
    static int32_t GetNumNodes(); // (inferred)
    static const TaxiWaypoint& GetNode(uint32_t index); // (inferred)

    private:
    static void GeneratePaths();
    static void RecursePath(uint32_t iToNode, uint32_t parent, int32_t cost);
    static float CalculateAccurateDistance(uint32_t index, uint32_t parent);
    static void FreeRouteLines();
};

bool TaxiRouteExists(uint32_t from, uint32_t to);
int32_t TaxiNodeCost(uint32_t index);


#endif
