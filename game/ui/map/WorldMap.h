#ifndef WOW_SOURCE_UI_WORLDMAP_H
#define WOW_SOURCE_UI_WORLDMAP_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "engine/storm/stpl.h"

struct lua_State;
class AreaPOIRec;
class C3Vector;
class CSimpleFrame;
class CSimpleModel;
class WorldMapContinentRec;

struct DebugElement {
    int32_t unused_0000;
    int32_t unused_0004;
    int32_t m_array1 [6];
    int32_t m_array2 [4];
    int32_t m_computed48;
    int32_t m_computed52;
    int32_t m_computed56;
    int32_t m_extra60;
    int32_t m_extra64;
    int32_t m_extra68;
    float m_extra76;
    void* unused_004C;
    int32_t unused_0050;
    int32_t unused_0054;
    int32_t unused_0058;
    int32_t unused_005C;
    int32_t unused_0060;
    int32_t unused_0064;
    int32_t unused_0068;
};

struct WorldMapContinentInfo {
    int32_t mapID;
    int32_t areaID;
    TSFixedArray<int32_t> zones;
    uint32_t m_zoneMap[128][128];
    // WorldMapContinent.dbc boundaries scaled into world map coordinates, and its world map ID.
    float topBoundary;
    float leftBoundary;
    float bottomBoundary;
    float rightBoundary;
    int32_t worldMapID;

    WorldMapContinentInfo();
};

struct WorldMapLandmarkInfo {
    int32_t id;
    float x;
    float y;
    BOOL isGraveyard;
    BOOL isGossip;
};

bool WorldMapTransformPosition(int32_t mapID, float x, float y, int32_t* outMapID, float* outX, float* outY, int32_t* outDungeonMapID);

// CGWorldMap::m_currentContinent/m_currentZone values below zero. Lua reports both one higher, so
// WORLD and COSMIC are FrameXML's WORLDMAP_WORLD_ID (0) and WORLDMAP_COSMIC_ID (-1).
constexpr int32_t WORLDMAP_CONTINENT_WORLD = -1;
constexpr int32_t WORLDMAP_CONTINENT_COSMIC = -2; // Shows m_currentOrphanZone.
constexpr int32_t WORLDMAP_ZONE_NONE = -1; // Continent view (GetCurrentMapZone 0).

// GetMapLandmarkInfo textureIndex returned for graveyard landmarks.
constexpr int32_t WORLDMAP_LANDMARK_TEXTURE_GRAVEYARD = 6;

class CGWorldMap {
    public:
    static uint32_t m_numLandmarks;
    static uint32_t m_numOverlays;
    static int32_t m_currentContinent;
    static int32_t m_currentZone;
    static int32_t m_currentDungeonMap;
    static int32_t m_currentOrphanZone;
    static TSFixedArray<WorldMapContinentInfo> m_continents;
    static TSGrowableArray<WorldMapLandmarkInfo> m_landmarks;
    static TSGrowableArray<int32_t> m_overlays;
    static TSFixedArray<int32_t> m_orphanZones;
    static CSimpleModel* m_playerArrowFrame;
    static CSimpleModel* m_playerMiniArrowFrame;
    static CSimpleModel* m_playerArrowEffectFrame;
    static CSimpleModel* m_playerMiniArrowEffectFrame;
    static void CreateArrowFrame(CSimpleFrame* parent);
    static void CreateMiniArrowFrame(CSimpleFrame* parent);
    static void UpdateArrowFrames();
    static void ProcessClick(float x, float y);
    static void SetDungeonLevel(int32_t level);
    static void EnterWorld();
    static void LeaveWorld();
    static bool GetContinentPosition(float x, float y, int32_t mapID, float* mapX, float* mapY);
    static void InitializeGame();
    static void ShutdownGame();
    static void ClearArrowFrames();
    static void SetMapToCurrentZone(int32_t debug);
    static void RefreshCurrentMap();
    static void SetMap(uint32_t continent, uint32_t zone, int32_t dungeonMap);
    static int32_t GetZoneID(uint32_t continent, uint32_t zone);
    static uint32_t GetNumZones(uint32_t continent);
    static int32_t GetCurrentDungeonMap();
    static bool TransformPosition(int32_t mapID, float x, float y, int32_t* newMapID, float* newX, float* newY, int32_t* dungeonMapID);
    static int32_t GetDungeonMapFromChunk(int32_t mapID, int32_t wmoGroupID, float z);
    static WorldMapContinentRec* GetContinentRec(int32_t mapID);
    static bool GetWorldPosition(const C3Vector& position, int32_t mapID, float* x, float* y, bool* outland, bool noClamp, int32_t dungeonMapID);
    static void GetPOIPosition(const AreaPOIRec* poi, float* x, float* y);
    static int32_t GetNumDungeonLevels();
    static const char* GetZoneName(uint32_t continent, uint32_t zone);
    static int32_t GetMapHighlight(float x, float y);
    static const char* GetCurrentMapName();
    static int32_t GetCurrentMapHeight();
    static bool GetPlayerPosition(WOWGUID guid, float* x, float* y);
    static int32_t GetCurrentAreaID();

    private:
    static int32_t GetMapAreaFromPos(float x, float y);
};

void WorldMapRegisterScriptFunctions();
void WorldMapUnregisterScriptFunctions();

inline WorldMapContinentInfo::WorldMapContinentInfo() {
    this->topBoundary = 0.0f;
    this->leftBoundary = 0.0f;
    this->bottomBoundary = 0.0f;
    this->rightBoundary = 0.0f;
}

int32_t PlayerExploredZonesUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);

#endif
