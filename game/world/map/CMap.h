#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/CImVector.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPC.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPNCT2.h"
#include "engine/storm/stpl.h"
#include "game/world/map/MapDefs.h"
#include "engine/math/C2Vector.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/terrain/FarGround.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/map/Types.h"
#include "game/entities/objects/WGUID.h"
#include "engine/services/Types.h"
#include "game/world/terrain/TerrainData.h"

class C2Vector;
class C44Matrix;
class CAaSphere;
struct CFacet;
class CFrustum;
class CWFrustum;
class CM2Model;
class CMapAreaTexture;
class CDetailDoodadInst;
class CMapBaseObj;
class CMapBaseObjLink;
class CMapChunk;
class CMapDoodadDef;
class CMapLight;
class CMapObjDef;
class CMapObjDefGroup;
class CMapObjGroup;
class CMapStaticEntity;
class CiRect;
class SFileImpl;
class SFile;
namespace World { class FacetData; class TriData; struct LiquidQueryResult; class ObjectCollisionData; class HitTestDebug; }

struct CGxBuf;
struct CGxPool;
class CGxShader;
class CChunkLiquid;
class CMapArea;
class FVBBList;
class CMapAreaMed;
struct CMapEntity;
class LiquidTypeRec;
struct DoodadPlacement;
struct BuildingPlacement;

class CMapAreaEntry {
    public:
    CMapArea* m_area;
    float m_dist;
};

struct BuildingDoodad;

struct CGxVertexPT0T1 {
    public:
    C3Vector m_position;
    C2Vector m_texture0;
    C2Vector m_texture1;
};

struct CMapFootprint {
    C3Vector m_position;
    uint32_t m_alpha;
    uint32_t m_textureIndex;
    uint32_t unused_0014;
    uint32_t m_startTime;
    TSGrowableArray<CGxVertexPT0T1> m_vertices;
    TSLink<CMapFootprint> m_link;
};

class CMapObj;

class CMapFootprintTexture {
    public:
    HTEXTURE m_texture;
    TSGrowableArray<uint32_t> m_footprintIndices;
    uint32_t m_vertexCount;

    CMapFootprintTexture();
};

// Frame state passed to a map entity's MAP_OBJECT_FUNC by CWorldScene.
enum MAP_OBJECT_FUNC_FLAGS : uint32_t {
    MAP_OBJECT_FUNC_NONE = 0x0,
    MAP_OBJECT_FUNC_VISIBLE = 0x1, // Passed the frustum and occlusion tests; returning nonzero links it for rendering.
    MAP_OBJECT_FUNC_NEAR_CAMERA = 0x2, // Culled but within ~33.3 yards of the camera; its model keeps animating.
    MAP_OBJECT_FUNC_IN_SCENE = 0x4, // Reached the cull pass this frame (m_culled is not CULL_UNTESTED).
};

using MAP_OBJECT_FUNC = int32_t (*)(void*, uint32_t, uint64_t, uintptr_t); // flags: MAP_OBJECT_FUNC_FLAGS

struct MapObjIntersectCandidate {
    CMapObjDef* def;
    CMapObjDefGroup* group;
    float t;
};

struct MapObjIntersectData {
    CMapObjDef* mapObjDef;
    CMapObjDefGroup* group;
    float t;
    int32_t faceIndex;
    int16_t interior;
};

class CDestructibleProxy {
    public:
    static void FindOrCreate(CDestructibleProxy* proxy);
    static void FreeMatching(CDestructibleProxy* proxy);

    uint32_t unused_0000;
    TSLink<CDestructibleProxy> m_link;
    CAaSphere m_sphere;
    uint32_t m_uniqueId;
};

class CMap {
    public:
    static void UpdateDoodadDefTransform(CMapDoodadDef* doodadDef, const C44Matrix& matrix);
    static void UpdateDoodadDefBounds(CMapDoodadDef* doodadDef);
    static CMapObjDef* CreateMapObjDef(const char* fileName, const C3Vector* position, float facing, BOOL waitLoad, uint32_t doodadSetCount, const int16_t* doodadSets, float* radius, uint32_t id);
    static void SnapBaseObjToSubChunk(CMapBaseObj* baseObj, const C3Vector* position, float facing);
    static void UpdateDoodadDef(CMapDoodadDef* doodadDef, const C3Vector* position, float facing);
    static TSGrowableArray<CGxVertexPC> debugVertexArray;
    static TSGrowableArray<uint16_t> debugIndexArray;
    static CMapLight* s_mapLight;
    static CMapLowDetail s_lowDetail;
    /// The map that is loaded: which tiles it has and what holds for all of them.
    static TerrainMap s_map;
    /// Whether the programs of the newer client draw the map that is loaded, where the player has them: one of the newer files always, one of the
    /// older files where the setting modernStockMaps was on as it was loaded. How a map names its files is TerrainMap::filesByNumber.
    static bool DrawsNewer() { return CMap::s_drawsNewer; }
    static bool gTerrainPixelShadersValid;
    static bool enableTerrainShaderVertex;

    static int32_t bPreload;
    static BOOL s_isStreamingMode;
    static bool enableSpecular;
    static bool enableVertexShaders;
    static TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > mapObjDefLinkList;
    // Global doodad defs of a WMO-only map: hit-tested in dungeons, purged with the map (name inferred).
    static TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > doodadDefLinkList;
    static TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > s_globalLightList;
    static CGxBuf* lowDetailIndexBuf;
    static CGxPool* lowDetailIndexPool;
    static CGxShader* pixelShader_TerrainSM;
    static CGxShader* pixelShader_Terrain0_env;
    static CGxShader* vertexShader_Terrain[128];
    static CGxShader* pixelShader_Terrain3[96];
    static CGxShader* pixelShader_Terrain2[32];
    static CGxShader* pixelShader_Terrain1[32];
    static CGxShader* pixelShader_Terrain0[3];
    static int32_t oldSelectLightParm;
    static int32_t mapGetFacetsCount;
    static int32_t bspRecurseCount;
    static uint32_t s_queryTag;
    static uint32_t cCount;
    private:
    static TSList<CMapArea, TSGetExplicitLink<CMapArea> > areaList;
    static TSList<CMapDoodadDef, TSGetExplicitLink<CMapDoodadDef> > doodadDefList;
    static TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid> > chunkLiquidList;
    static CMapAreaMed* areaMedArray[MAP_AREA_COUNT]; // (inferred)

    public:

    static TSGrowableArray<uint32_t> scCollideList;
    // Capacity set by CMap::Initialize; the DX/DY walks stop 4 entries early because one step appends up to two cells.
    static const uint32_t COLLIDE_LIST_SIZE = 2048;
    // INLINED: appends one (cellX, cellY) pair to the vector query cell list.
    static void AddCollideCell(uint32_t cellX, uint32_t cellY) {
        CMap::scCollideList.m_data[CMap::cCount++] = cellX;
        CMap::scCollideList.m_data[CMap::cCount++] = cellY;
    }
    static int32_t bActive;
    static int32_t bDungeon;
    static BOOL s_useSSE;
    static float s_liquidAlphaScale;
    static uint32_t* lightHeap;
    static uint32_t* cacheLightHeap;
    static uint32_t* mapObjGroupHeap;
    static uint32_t* mapObjHeap;
    static uint32_t* baseObjLinkHeap;
    static uint32_t* areaHeap;
    static uint32_t* areaMedHeap;
    static CMapAreaLowHeap* areaLowHeap;
    static uint32_t* chunkHeap;
    static uint32_t* doodadDefHeap;
    static uint32_t* entityHeap;
    static uint32_t* mapObjDefGroupHeap;
    static uint32_t* mapObjDefHeap;
    static uint32_t* chunkLiquidHeap;
    static FVBBList s_vbbList;
    static TSExplicitList<CMapRenderChunk, offsetof(CMapRenderChunk, m_renderChunkLink)> s_mapRenderChunkFreeList;
    static TSExplicitList<CMapChunkBuf, offsetof(CMapChunkBuf, m_link)> s_chunkBufFreeList;
    static TSList<CMapChunk, TSGetExplicitLink<CMapChunk> > mapChunkUpdateList;
    static TSList<CMapEntity, TSGetExplicitLink<CMapEntity> > entityList;
    static TSList<CMapLight, TSGetExplicitLink<CMapLight> > lightList;
    // Every prepared ADT area (PrepareArea links, PurgeMaps frees).
    static TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > areaLinkList;
    static TSList<CDetailDoodadInst, TSGetExplicitLink<CDetailDoodadInst> > mapDetailDoodadUpdateList;
    static TSExplicitList<CMapRenderChunk, offsetof(CMapRenderChunk, m_renderChunkLink)> mapRenderChunkUpdateList;
    static bool enableSpecularTerrain;
    /// What DrawsNewer says.
    static bool s_drawsNewer;
    static char wdtFilename[256];
    static char mapName[256];
    static char mapPath[256];
    static C3Vector s_subchunkCoords[5];

    static int32_t s_subchunkIndices[8];
    static int32_t s_fanIndices[8];

    static TSHashTable<CMapObjDef, HASHKEY_NONE> mapObjDefHash;
    static TSExplicitList<CDestructibleProxy, offsetof(CDestructibleProxy, m_link)> destructibleProxies;
    static HASHKEY_NONE s_mapObjDefHashKey;
    static int32_t enableChunkBatching;
    static TSList<CChunkLiquid, TSGetExplicitLink<CChunkLiquid> > mapChunkLiquidUpdateList;
    static TSList<CMapChunk, TSGetExplicitLink<CMapChunk> > chunkList;

    static void ClearAllRenderChunks();
    static void ClearChunkDetailDoodads();
    static void Destroy();
    static void FootprintDestroy();
    static void FootprintInitialize();
    static void FreeMapObj(CMapObj* mapObj);
    static void Initialize();
    static void InitializeLiquidTables();
    static void InitializePCFShaders();
    static bool QueryAreaId(CMapEntity* entity, uint32_t& areaId);
    static void Unload();
    static void ValidateShaders();
    static CGxShader* GetPixelShader(bool bigAlpha, bool baseLayer, bool specular);
    static CGxShader* GetTerrainPixelShader(int32_t bigAlpha, int32_t layers, int32_t shadowMode, int32_t specular, int32_t unlitLayers);
    static void Load(const char* mapName, int32_t zoneID);
    static void LoadTex();
    static void LoadWdt();
    static void PlaceGlobalBuilding(const TerrainMap& map);
    static HTEXTURE LoadTexture(const char* fileName);
    static int32_t SafeOpen(const char* fileName, SFileImpl** file);
    static int32_t SafeRead(const char* fileName, SFileImpl* file, void* buffer, uint32_t size);
    static CMapArea* AllocArea();
    static CMapArea* GetLoadedArea(int32_t areaX, int32_t areaY);
    // INLINED: area table lookups by area, chunk (16 per area) and cell (128 per area) coordinates.
    static int32_t GetAreaIndex(int32_t areaX, int32_t areaY) {
        return MAP_AREAS_PER_AXIS * areaY + areaX;
    }
    static CMapArea* GetArea(int32_t areaX, int32_t areaY) {
        return CMap::m_areaTable[CMap::GetAreaIndex(areaX, areaY)];
    }
    static CMapArea* GetAreaForChunk(int32_t chunkX, int32_t chunkY) {
        return CMap::GetArea((chunkX >> MAP_CHUNK_TO_AREA_SHIFT) & MAP_AREA_INDEX_MASK, (chunkY >> MAP_CHUNK_TO_AREA_SHIFT) & MAP_AREA_INDEX_MASK);
    }
    static CMapArea* GetAreaForCell(int32_t cellX, int32_t cellY) {
        return CMap::GetArea((cellX >> MAP_CELL_TO_AREA_SHIFT) & MAP_AREA_INDEX_MASK, (cellY >> MAP_CELL_TO_AREA_SHIFT) & MAP_AREA_INDEX_MASK);
    }
    static CMapArea* GetAreaAtPosition(const C2Vector* pos);
    static CMapChunk* GetChunkAtPosition(const C2Vector* pos);
    static CMapAreaLow* AllocAreaLow();
    static bool QueryTris(const CAaBox& box, World::TriData* triData, uint32_t flags);
    static bool GetTriSubchunk(CMapChunk* chunk, const CiRect* rect, const CAaBox* box);
    static bool QueryTrisMapObjDefs(const CAaBox& box, World::TriData* triData, uint32_t flags);
    static uint32_t QueryIntersectingModels(CM2Model** doodads, uint32_t maxDoodadsToReturn, const CAaBox& box, uint32_t flags);
    static void BuildFootprintMatrix(C44Matrix& matrix, const float* size, int32_t left, float facing);
    static void NewFootprint(int32_t textureId, const float* size, const C3Vector* position, float facing, int32_t left, int32_t terrainType, int32_t activePlayer);
    static void FreeAreaLow(CMapAreaLow* areaLow);
    static void RenderLowDetail(CMapAreaLow* area);
    /// @param colours  null for white
    static void BuildLowDetailGridVertices(CMapAreaLow* area, CGxBuf* buf, const FarGround::Colours* colours);
    static void BuildLowDetailGridIndices(const uint16_t* holes, int32_t pass, CGxBuf* buf);
    static void FreeArea(CMapArea* area);
    static void FreeAreaMed(CMapAreaMed* areaMed);
    static void FreeChunk(CMapChunk* chunk);
    static void FreeEntity(CMapEntity* entity);
    static void FreeLight(CMapLight* light);
    static void FreeMapObjDefGroup(CMapObjDefGroup* mapObjDefGroup);
    static void FreeDoodadDef(CMapDoodadDef* doodadDef);
    static void FreeMapObjDef(CMapObjDef* mapObjDef);
    static void PurgeMapObjDef(CMapObjDef* mapObjDef);
    static void PurgeMapObjDefGroup(CMapObjDefGroup* mapObjDefGroup);
    static void DestroyLight(CMapLight* light);
    static void ClearChunkSortList();
    static void ProcessDetailDoodadUpdateList();
    static void UpdateBarriers();
    static void FreeMapObjGroup(CMapObjGroup* mapObjGroup);
    static void FreeRenderChunk(CMapRenderChunk* renderChunk);
    static CMapChunk* AllocMapChunk();
    static CMapRenderChunk* AllocRenderChunk();
    static CMapBaseObjLink* AllocBaseObjLink(CMapBaseObj* owner);
    static CMapDoodadDef* AllocDoodadDef();
    static CMapObjDef* AllocMapObjDef();
    static CMapObj* AllocMapObj();
    static CMapEntity* AllocEntity(int32_t linkToHead);
    static CMapObjGroup* AllocMapObjGroup();
    static CMapObjDefGroup* AllocMapObjDefGroup();
    static CMapLight* AllocLight();
    static CMapObjDef* CreateMapObjDef(const char* fileName, const BuildingPlacement& placement, C3Vector* center, bool cached);
    /// Reads the setting modernModels and forgets the answers of FindModelByNumber: when a map is loaded.
    static void LoadModelsByNumber();
    /**
     * The name of the file of a model that a tile or a building names by number: the one the tables give, else the one made of the
     * number. The answer is kept for each number, and a model that is not made is said once in the console.
     *
     * @return null when the model is not to be made: the setting modernModels was off when the map was loaded, or the archives do not
     *         have the file. The name stays until the next map is loaded.
     */
    static const char* FindModelByNumber(uint32_t file);
    static CMapDoodadDef* CreateDoodadDef(const char* fileName, const DoodadPlacement& placement, C3Vector* center);
    static CMapDoodadDef* CreateDoodadDef(const char* fileName, const C3Vector* position, float facing, BOOL waitForLoad);
    static CMapLight* CreateLight(uint8_t dynamic, uint8_t excludeFromMapObjLighting);
    static CMapDoodadDef* CreateDoodadDef(uint32_t doodadRef, const BuildingDoodad* doodadDef, const char* name, uint32_t key, C44Matrix* mat, uint16_t doodadSet);
    static void FreeBaseObjLinksInBounds(CAaBox* box);
    static void FreeBaseObjLink(CMapBaseObjLink* link);
    static void LinkDoodadDefToMapObjDefs(CMapDoodadDef* doodadDef, CMapObjDef* skip);
    static void Preload();
    static void LoadArea(CMapArea* area);

    /// The files of a tile.
    enum TILE_FILE : uint32_t {
        TILE_FILE_ROOT,
        TILE_FILE_TEXTURES,
        TILE_FILE_OBJECTS,
        TILE_FILE_FAR_OBJECTS,
        TILE_FILE_COARSE_GROUND,
        TILE_FILE_FAR_PICTURE,
        TILE_FILE_FAR_NORMALS,
    };

    /**
     * Writes the name of a file of a tile of the loaded map. On a map that names its files by number, the name is
     * the one the tables give that number; a number no table names is the file with the usual name beside the map.
     *
     * @return    false for a file the tile does not have: out is then empty
     */
    static bool TileFileName(int32_t tileX, int32_t tileY, TILE_FILE kind, char* out, size_t outSize);
    /**
     * Writes the name of a file something of a tile names, by number or by a text of the tile. A number no table
     * names is said once in the console, with the tile.
     *
     * @param extension    of the files of this kind, without its dot
     * @return             false when nothing names the file: what needs it is then left out
     */
    static bool PlacedFileName(const TerrainTile& tile, uint32_t file, uint32_t name, const char* extension, const CMapArea* area, char* out, size_t outSize);
    static void PrepareUpdate(bool addToScene);
    static uint32_t ComputeDoodadLoadProgress(CMapChunk* chunk, float* progress, uint32_t total);
    static uint32_t ComputeMapObjLoadProgress(CMapChunk* chunk, float* progress, uint32_t total);
    static void PurgeMaps();
    static void ClearAllFootprints();
    static void RenderFootprints();
    static void PreUpdateAreas(bool addToScene);
    static void UpdateArea(int32_t addToScene, CMapArea* area, CiRect* chunkRect, int32_t depth);
    static bool QueryShadow(C3Vector* pos);
    static const DepthCoordTable* GetDepthCoordTable(uint32_t liquidType);
    static CChunkLiquid* AllocChunkLiquid();
    static void CreateWaterRipple(const C3Vector& pos, float facing, float size, float duration, float width, float growth, int32_t type, int32_t player);
    static void QueryLiquidSounds(C3Vector* pos, float radius, TSGrowableArray<World::LiquidQueryResult>& results);
    static bool QueryLiquidStatus(C3Vector* pos, int32_t* liquidType, float* height, int32_t* unknown4, int32_t checkGround);
    static bool QueryLiquidTerrain(const C3Vector* pos, int32_t* liquidType, float* height, int32_t checkGround);
    static void RenderWaterRipples();
    static void FreeChunkLiquid(CChunkLiquid* liquid);
    static void FreeAllChunkLiquids();
    static void ProcessChunkLiquidUpdateList();
    static void PrepareMapDoodadDefs();
    static void ProcessRenderChunkUpdateList();
    static CMapEntity* ObjectCreate(CM2Model* model, MAP_OBJECT_FUNC func, void* funcParam, uint64_t param64, uintptr_t param32, uint32_t flags);
    static CMapEntity* ObjectCreateStatic(CM2Model* model, const C44Matrix& matrix, MAP_OBJECT_FUNC func, void* funcParam, uintptr_t param32);
    static CMapEntity* ObjectCreateStaticEx(CM2Model* model, const C44Matrix& matrix, MAP_OBJECT_FUNC func, void* funcParam, uint64_t param64, uintptr_t param32, const char* file, int32_t line);
    static void ObjectUpdate(CMapEntity* baseObj, C44Matrix& mat, CAaBox& box, CAaSphere& sphere, C3Vector& vec, bool skipEntityUpdate, uint32_t splitBodyBone);
    static void PrepareEntitys(int32_t addToScene);
    static void LinkStaticEntityMultiple2(CMapStaticEntity* entity);
    static void LinkStaticEntity(CMapStaticEntity* entity, C3Vector& top, C3Vector& bottom, C3Vector& mid, int32_t& outInterior, int32_t& outHit, MapObjIntersectData* interiorHit, MapObjIntersectData* groundHit);
    static void UpdateEntity(CMapEntity* entity);
    static void LinkStaticEntityMultiple2ToMapObjDefInterior(CMapStaticEntity* entity, CMapObjDef* mapObjDef, CMapObjDefGroup* mapObjDefGroup);
    static void LinkObjectToMapObjDefGroup(CMapStaticEntity* object, CMapObjDefGroup* mapObjDefGroup);
    static void LinkStaticEntitySingle2(CMapStaticEntity* entity);
    static void LinkStaticEntity(CMapStaticEntity* entity);
    static void LinkIntersectMapObjDefGroup(CMapObjDef* mapObjDef, CMapObjDefGroup* mapObjDefGroup, C3Vector& start, C3Vector& end, MapObjIntersectData* interiorHit, MapObjIntersectData* groundHit);
    static bool LinkIntersectMapObjDef(CMapObjDef* mapObjDef, C3Vector& start, C3Vector& end, C3Vector& mid, MapObjIntersectData* interiorHit, MapObjIntersectData* groundHit);
    static bool LinkIntersectMapObjDefs(C3Vector& start, C3Vector& end, C3Vector& mid, MapObjIntersectData* interiorHit, MapObjIntersectData* groundHit, CMapChunk* chunk);
    static bool GetHeightTerrain(CMapChunk* chunk, C3Vector& pos, int32_t cellX, int32_t cellY, float* outHeight);
    static void QueryDoodadDefHitTests(TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> >* list, const C3Vector& start, const C3Vector& end);
    static void VectorIntersectMapObjs(CMapChunk* chunk, const C3Vector& start, const C3Vector& end, float* t);
    static bool QueryHeight(const C3Vector& position, float range, float* height);
    static bool LinkStaticEntityGetChunk(C3Vector& pos, float* outHeight, CMapChunk** outChunk);
    static void ClassifyStaticEntityLink(CMapStaticEntity* entity, CMapObjDef* mapObjDef, CMapObjDefGroup* mapObjDefGroup, uint32_t faceInfo, C3Vector* pos);
    static bool LinkObjectToMapExterior(CMapStaticEntity* object);
    static bool QueryGroundTypeTerrain(C3Vector* pos, uint32_t* groundType);
    static int32_t QueryAreaIdTerrain(const C3Vector* pos);
    static void LinkStaticEntityMultiple2ToMapObjDefExterior(CMapStaticEntity* entity);
    static void EnableLight(CMapLight* light);
    static void UpdateLight(CMapLight* light);
    static void UpdateLightBounds(CMapLight* light);
    static bool Intersect(C3Vector* start, C3Vector* end, C3Vector* hitPoint, float* dist, uint32_t flags, World::HitTestDebug* hitInfo);
    static bool VectorIntersect(C3Vector* start, C3Vector* end, uint32_t flags, uint32_t defIgnoreFlags, float* distance, CMapObj** outMapObj, CMapObjDef** outMapObjDef, CMapObjDefGroup** outMapObjDefGroup);
    static bool VectorIntersectTerrain(C3Vector* start, C3Vector* end, float* t, uint32_t queryFlags, CMapChunk** chunk);
    static void VectorIntersectDoodadDefs(TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> >* list, uint32_t flags);
    static void VectorIntersectEntitys(TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> >* list, uint32_t flags);
    static void VectorIntersectDoodadDefs(TSExplicitList<CMapBaseObjLink, offsetof(CMapBaseObjLink, refLink)>* list, uint32_t flags);
    static bool LocateViewerMapObjs(C3Vector& start, C3Vector& end, float dist, CMapObjDef** outDefs, uint32_t* outGroups);
    static void TestQueryAdd(const CFacet& facet, CImVector color, const C44Matrix* mat);
    static bool QueryLiquidStatusMapObjsExt(C3Vector* pos, int32_t* liquidType, float* height);
    static bool GetFacets(CAaBox* queryBox, CAaBox* box, World::FacetData* facetData, uint32_t flags, uint32_t* status);
    static bool QueryFacets(CFrustum* frustum, World::FacetData* facetData, uint32_t flags, uint32_t* count);
    static int32_t GetFlightBounds(const C3Vector& pos, float* height, int32_t which);
    static int32_t QueryFlightBounds(const C3Vector& pos, float* height);

    uint8_t unused_0000[180];
    uint32_t unused_00B4;

    private:
    static constexpr uint32_t DEPTH_TABLE_CNT = 2;
    static CMapArea* m_areaTable[MAP_AREA_COUNT];
    static float s_depthCoordTable0[256];
    static float s_depthCoordTable1[256];
    static const DepthCoordTable* const s_depthCoordTables[DEPTH_TABLE_CNT];

    static bool GetMapObjFacets(CAaBox* queryBox, CAaBox* box, World::FacetData* facets, uint32_t flags, uint32_t* status);
    static bool GetChunkFacets(int32_t chunkX, int32_t chunkY, CiRect* subRect, CAaBox* queryBox, CAaBox* box, World::FacetData* facetData, uint32_t flags);
    static bool GetChunkLiquidFacets(CMapChunk* chunk, CAaBox* box, CiRect* rect, CChunkLiquid* liquid, World::FacetData* facets);
    static bool GetChunkLiquidFacets(CMapChunk* chunk, CWFrustum* frustum, CiRect* rect, CChunkLiquid* liquid, World::FacetData* facets);
    static bool GetChunkFacets(int32_t chunkX, int32_t chunkY, CiRect* subRect, CFrustum* frustum, World::FacetData* facetData, uint32_t flags);
    static bool GetMapObjFacets(CFrustum* frustum, World::FacetData* facets, uint32_t flags, uint32_t* status);
    static void QueryDestructibleFacets(TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> >* list, CAaBox* box, World::FacetData* facets, uint32_t flags);
    static void AppendDestructibleFacets(World::ObjectCollisionData* data, CAaBox* box, World::FacetData* facets, WOWGUID guid);
    static CFacet* BuildImpassableFacets(World::FacetData* facets, C3Vector* up, C3Vector* edge, C3Vector* normal, C3Vector* origin);
    static void CreateImpassableFacets(CMapChunk* chunk, CAaBox* box, World::FacetData* facets);
    static bool CreateFlightBoundsFacets(int32_t areaX, int32_t areaY, CAaBox* box, World::FacetData* facets);
    static void AppendMapObjFacets(CMapDoodadDef* def, CAaBox* box, World::FacetData* facets);
    static bool GetDoodadDefFacets(TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> >* linkList, CAaBox* box, World::FacetData* facets, uint32_t flags);

    static void RemoveAreaFromTable(const CMapArea* area); // (inferred)
    static bool VectorIntersectSubChunkList(C3Vector* start, C3Vector* end, float* distance, uint32_t queryFlags, CMapChunk** hitChunk);
    static void SetHitTestDebug(World::HitTestDebug* hitInfo, CMapBaseObj* hitObject);

    public:
    static void PurgeArea(CMapArea* area);

    private:
    static bool GetTrisTerrain(const CAaBox& box, World::TriData* triData, uint32_t flags);
    static bool GetTrisChunk(int32_t chunkX, int32_t chunkY, const CiRect& cellRect, const CAaBox& box, World::TriData* triData, uint32_t flags);
    static CMapArea* PrepareArea(int32_t areaIndexX, int32_t areaIndexY);
    static void PrepareMapObjDefs(bool addToScene);
    static void PrepareMapObjDef(CMapObjDef* mapObjDef, CMapObj* mapObj);
    static void CreateMapObjDefGroups(CMapObj* mapObj, CMapObjDef* mapObjDef);
    static void LinkLightToMapObjDefs(CMapLight* light);
    static void LinkLightToChunks(CMapLight* light);
    static void VectorIntersectSY(CiRect& rect);
    static void VectorIntersectSX(CiRect& rect);
    static void VectorIntersectDY(C3Vector& start, C3Vector& end, CiRect& sRect);
    static void VectorIntersectDX(C3Vector& start, C3Vector& end, CiRect& sRect);
    static bool enablePixelShaders;
    static int32_t uniqueId;
    static int32_t freeCounts[11];
    static int32_t counts[11];
    static TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup> > mapObjDefGroupList;
    static TSHashTable<CMapDoodadDef, HASHKEY_DWORD> doodadDefHash;

};

extern int32_t s_mapId;
extern WOWGUID s_lastCollisionGUID;

const LiquidTypeRec* GetLiquidTypeRecForArea(uint32_t areaId, uint16_t liquidType);
class WMOAreaTableRec;
WMOAreaTableRec* GetWMOAreaRec(int32_t wmoId, int32_t nameSet, int32_t groupId);

CGxTex* ProjectTex2dGetModFadeTex();
