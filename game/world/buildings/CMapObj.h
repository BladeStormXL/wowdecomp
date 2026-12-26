#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"
#include "engine/math/geometry/CWFrustum.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/lighting/DayNight.h"
#include "engine/services/Types.h"

struct MINIMAPQUADINFO;
class C2Vector;
class C44Matrix;
class CFrustum;
class CWFrustum;
class CMapObjDefGroup;
struct C3Segment;

class C3Vector;
class C4Plane;
class CAsyncObject;
class CMapObj;
class CMapObjDef;
class CMapObjGroup;
class CShaderEffect;
struct BuildingDoodad;
struct BuildingDoodadSet;
struct SMOFog;
struct BuildingGroupInfo;
class CAaSphere;
struct BuildingDrawData;
struct BuildingRoot;
struct BuildingRootLoad;
struct BuildingGroup;
struct BuildingLamp;
struct BuildingLight;
struct BuildingMaterial;
struct BuildingPortal;
struct BuildingBatch;
class CRect;
struct SPortalExt;
class CPortalView;
struct BuildingPortalRef;
struct SMOVisibleBlock;
namespace World { struct LiquidQueryResult; }

class CMapObjIndex {
    public:
    int32_t m_objectIndex;
};

using RENDER_CALLBACK = void (*)(uint32_t, void*);

class CMapObj : public CMapObjIndex, public TSHashObject<CMapObj, HASHKEY_NONE> {
    friend class CMapObjGroup; // (inferred) uses CreateMaterial
    public:
    enum SHADER_TYPE : uint32_t {
        DIFFUSE = 0,
        SPECULAR = 1,
        METAL = 2,
        ENVIRONMENT = 3,
        OPAQUE_EFFECT = 4,
        ENVIRONMENT_METAL = 5,
        COMPOSITE = 6,
        SHADER_COUNT = 7,
    };

    enum SHADER_FOG_MODE : int32_t {
        CACHE_RESET = -1,
        DISABLED = 0,
        INTERIOR_COLOR = 1,
        EXTERIOR_COLOR = 2,
        BLACK_COLOR = 4,
        INTERIOR_BLACK = 5,
        EXTERIOR_BLACK = 6,
    };

    enum SHADOW_CONTEXT : int32_t {
        INVALID = -1,
        EXTERIOR = 0,
        INTERIOR = 1,
    };

    enum LIGHTING_MODE : int32_t {
        CACHE_INVALID = -1,
        UNLIT = 0,
        DAY_NIGHT = 1,
        DAY_NIGHT_MID = 2,
        PARENT_COLOR = 3,
    };

    enum RENDER_MODE : int32_t {
        COLLISION_FACES = 0,
        DETAIL_FACES = 1,
        RENDER_FACES = 2,
        TRANSPARENT_FACES = 3,
        COLLIDABLE = 4,
        DEFAULT_RENDER = 5,
#ifdef WOWDECOMP_DEBUG_FEATURES
        // Debug feature: two modes of 4.1's CMapObj::RenderGroupDebug (there 5 and 6, before its DEFAULT_RENDER),
        // after the 3.3.5 ones here.
        NO_CAM_COLLIDE_FACES = 6, // RenderGroupNoCamCollide
        TEXTURE = 7, // RenderGroupTexture
#endif
    };

    static void RenderMapObjGroupsShadowMap(CMapObjGroup** groups, uint32_t count, C44Matrix** groupMatrices, const C44Matrix& translation, CFrustum& frustum);
    bool QueryLighting(uint32_t groupNum, const C3Vector& point, uint32_t face, uint32_t doodadSet, CImVector* color, uint8_t* flag);
    bool QueryLighting(uint32_t groupNum, const C3Segment& seg, uint32_t doodadSet, CImVector* color, uint8_t* flag);
    static TSList<CMapObj, TSGetExplicitLink<CMapObj> > s_asyncLoadQueue;
    static TSList<CMapObjGroup, TSGetExplicitLink<CMapObjGroup> > s_loadedGroups;
    static int32_t bPoolsDirty;
    static RENDER_MODE s_renderMode;
    static void (CMapObj::*s_renderGroupExterior)(CMapObjGroup* group, uint32_t index);
    static void (CMapObj::*s_renderGroupInterior)(CMapObjGroup* group, uint32_t index);
    static CShaderEffect* s_classicShaders[SHADER_TYPE::SHADER_COUNT];
    static CShaderEffect* s_unifiedShaders[SHADER_TYPE::SHADER_COUNT];
    static LIGHTING_MODE s_lightingMode;
    static uint32_t s_maxLiquidQueryDepth;

    static void ClearCache(int32_t unused1);
    static void DestroyPools();

    BOOL IsAllLoaded();
    BOOL IsAllDrawable();
    bool TestConvexVolume(const C3Vector& point);
    static void Destroy();
    static void Initialize();
    static void RenderMapObjGroupsColor(CMapObjGroup** groups, uint32_t count, C44Matrix** matrices, const C44Matrix* world, const int32_t* color);
    static uint32_t CreateWmoIgnoreFlags(uint32_t flags);
    static void PrepareUpdate();
    static CMapObj* Create(char* fileName);
    static void PostloadCallback(void* arg);
    static void ParseCallback(void* arg);
    void CancelLoad();
    static void __stdcall RenderGroupCollidableFaces(CMapObjGroup* mapObjGroup);
    static void AsyncFailedCallback(CAsyncObject* object);
    static void ProcessAsyncLoadQueue();
    static CMapObjOccluder* AllocOccluder();
    static CMapObjOccluder* AllocOccluderNode(uint32_t* heap);
    static void CreateRefs(CMapObj* mapObj, CMapObjGroup* mapObjGroup, CMapObjDef* mapObjDef, CMapObjDefGroup* mapObjDefGroup);
    static void InitDefGroup(CMapObj* mapObj, CMapObjGroup* mapObjGroup, CMapObjDef* mapObjDef, CMapObjDefGroup* mapObjDefGroup);
    static void SetEmissiveAmbient(CImVector color);
    static void __stdcall RenderNormals(CMapObjGroup* group);
    static void InvokeGroupRenderCallback(CMapObj* mapObj, uint32_t groupNum);
    static void SetGroupRenderCallback(RENDER_CALLBACK callback, void* param);
    static void SetRenderModeLight();
    static void UpdatePools();
    static void Delete(CMapObj* mapObj);
    static void FreeOccluderEntry(uint32_t* heap, CMapObjOccluder* occluder);
    static void FreeOccluder(CMapObjOccluder* occluder);
    static void SetEmissiveColor(CImVector color);
    static void SelectWorldShaders();

    char wmoName [260];
    /// What the root file holds. Never null: empty until the file is read and attached.
    std::unique_ptr<BuildingRoot> root;
    /// What the drawing keeps of a newer building; null until it is seen.
    std::unique_ptr<BuildingDrawData> drawData;
    /// Of a newer building: the lamps its groups that were read name, each once, in the space of the building.
    std::vector<BuildingLamp> lamps;
    /// The read in progress, while asyncObject is set.
    BuildingRootLoad* load;
    int32_t unused_01A4;
    CAaBox bbox;
    float distToCamera;
    TSLink<CMapObj> asyncLoadLink;
    int32_t refCount;
    float flushTimer;
    CAsyncObject* asyncObject;
    BOOL isGroupLoaded;
    uint16_t interiorGroupCount;
    uint8_t unused_01E6[2];
    TSExplicitList<CMapObjGroup, offsetof(CMapObjGroup, asyncLoadLink)> m_mapObjGroupList;
    /// One for each group of the root, made when the root is attached.
    std::vector<CMapObjGroup*> groups;

    CMapObj();
    ~CMapObj();
    void Clear();
    /// How far `pos` is from the nearest way out that is less than `limit` away, all in yards of the building; FLT_MAX for none.
    float DistFromClosestExtPortal(CMapObjGroup* group, const C3Vector& pos, int32_t exteriorLit, float limit);
    void DistFromClosestExtPortal(uint32_t depth, uint32_t flags, CMapObjGroup* group, CMapObjGroup* fromGroup, const C3Vector& pos, float limit, float* dist);
    void ExteriorRender(CMapObjGroup* group, uint32_t index);
    void InteriorRender(CMapObjGroup* group, uint32_t index);
    void RenderGroupCollisionFaces(CMapObjGroup* group, uint32_t index);
    void RenderGroupDetailFaces(CMapObjGroup* group, uint32_t index);
    void RenderGroupRenderFaces(CMapObjGroup* group, uint32_t index);
    void RenderGroupTransFaces(CMapObjGroup* group, uint32_t index);
    void RenderGroupCollidable(CMapObjGroup* group, uint32_t index);
    void Init();
    void ReadGroup(uint32_t index);
    /**
     * Has the file of a group read into it. The file is closed with the read.
     *
     * @param level  of detail; for a lower one, group.whole is the group it belongs to
     */
    void StartRead(CMapObjGroup& group, SFileImpl* file, uint8_t level);
    /**
     * Chooses the level of detail of a group that is loaded, 0 for the whole one, and has it read when it is first wanted. On the main
     * thread.
     *
     * @param shown  the level it is drawn at now, which it keeps while the other is on its way
     * @return       a level that can be drawn: `wanted`, or a finer one
     */
    uint32_t AskGroupLevel(uint32_t index, uint32_t wanted, uint32_t shown);
    /// What is drawn of a group that is loaded: its level, or the group itself when that one is not there with all its textures.
    CMapObjGroup* GetGroupLevel(CMapObjGroup* group, uint32_t level) const;
    /// Those of a group that was read, for a newer building.
    void AddLamps(const BuildingGroup& group);
    void AttachRoot(std::unique_ptr<BuildingRoot> read);
    int32_t MaterialCount() const;
    int32_t GroupCount() const;
    int32_t PortalCount() const;
    int32_t LightCount() const;
    int32_t FogCount() const;
    int32_t ConvexVolumePlaneCount() const;
    void WaitLoad();
    void WaitLoadGroup(uint32_t index);
    void GetBounds(CAaBox* box);
    void GetBounds(CAaSphere& aaSphere);
    void GetGroupBounds(CAaSphere* sphere, int32_t index);
    void GetGroupBounds(CAaBox* box, int32_t index);
    int32_t GetDoodadSet(uint32_t doodadIndex);
    uint32_t GetGroupFlags(int32_t index);
    static uint32_t sMinimapTag;
    bool QueryMapObjMinimap(int32_t groupNum, CAaBox* box, TSStackArray<MINIMAPQUADINFO>* quads, uint32_t maxQuads, int32_t inside, uint8_t indoorArea);
    void GetMinimapQuads(CAaBox* box, TSStackArray<MINIMAPQUADINFO>* quads, uint32_t maxQuads);
    const BuildingGroupInfo* GetGroupInfo(int32_t index);
    BOOL IsGroupLoaded(int32_t index) const;
    const char* GetGroupName(int32_t index);
    CMapObjGroup* GetGroup(int32_t index, BOOL force);
    BuildingMaterial* GetMaterial(uint32_t mtlId) const; // (inferred)
    const SMOFog& GetFog(uint32_t index) const; // (inferred)
    BOOL IsGroupLoading(int32_t index) const;
    /// @param level  of detail: GetGroupLevel
    void RenderGroup(int32_t groupIndex, uint32_t level, C44Matrix& matrix, TSExplicitList<CWFrustum, offsetof(CWFrustum, link)>* frustumList);
    bool TestBounds(CAaBox& box);
    bool TestBounds(C3Vector& v0, C3Vector& v1);
    bool VectorIntersect(C3Vector& start, C3Vector& end, uint32_t flags, uint32_t groupIgnoreFlags, float* t, CMapObjDef* mapObjDef, float* normalDot, uint32_t* hitGroup);
    bool ContainsPointInBounds(C3Vector& point);
    bool TestGroupBounds(C3Vector& v0, C3Vector& v1, uint32_t index);
    bool TestGroupBounds(const C3Vector& point, uint32_t index);
    bool TestGroupBounds(CAaBox& box, uint32_t groupNum, BOOL requireLoaded);
    bool GroupBoundingBoxIntersectsSphere(C3Vector& pos, uint32_t groupNum, float radius);
    bool GetTris(const CWFrustum& frustum, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool GetTris(const CAaBox& box, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool GetLiquidFacets(const CAaBox& box, uint32_t flags, World::FacetData* facets, CMapObjDef* mapObjDef);
    bool VectorIntersectPortal(C3Segment& seg, float* t, int* outGroups, int useSphereTest);
    bool VectorIntersectPortals(uint32_t groupNum, C3Segment& seg, float* t, int32_t* outGroups);
    float CalcPortalFarthestDistance(const BuildingPortal* portal);
    void InvokeRenderCallback(uint32_t groupNum);
    void UnifiedRender(CMapObjGroup* group, uint32_t index);
    void RenderPortals(CMapObjGroup* group);
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature (WorldRender_Debug.cpp): holds the portal planes back until WorldDebugRenderLate.
    void DebugDeferPortals(CMapObjGroup* group);
    // Debug feature (WorldRender_Debug.cpp): the 0.5.3 / 0.9.1 BSP display (showMapObjBSP), a group renderer.
    void RenderGroupBsp(CMapObjGroup* group, uint32_t index);
    // Debug feature (WorldRender_Debug.cpp): the showMapObjBSP face modes as an overlay on the normal rendering.
    void RenderGroupFaceOverlayExterior(CMapObjGroup* group, uint32_t index);
    void RenderGroupFaceOverlayInterior(CMapObjGroup* group, uint32_t index);
    void RenderGroupFaceOverlay(CMapObjGroup* group, uint32_t index, void (CMapObj::*normalRender)(CMapObjGroup*, uint32_t));
    static void (CMapObj::*s_debugFaceRenderer)(CMapObjGroup* group, uint32_t index);
    // Debug feature (WorldRender_Debug.cpp): 4.1's NO_CAM_COLLIDE_FACES and TEXTURE renderers.
    void RenderGroupNoCamCollide(CMapObjGroup* group, uint32_t index);
    void RenderGroupTexture(CMapObjGroup* group, uint32_t index);
#endif
    CMapObjGroup* AttenTransVerts(CMapObjGroup* group);
    void SetupMapObjDefCull(C44Matrix& mat, C44Matrix& invMat, C3Vector& worldPos, C3Vector& camTarget);
    uint32_t TransformAndClipVerts(uint32_t noOcclusion, const C3Vector* verts, uint32_t vertCount, C3Vector& offset, C3Vector*& clippedVerts, uint32_t& clippedCount);
    void AddExteriorPortalView(const BuildingPortal* portal, const BuildingPortalRef* ref, SPortalExt* ext, uint32_t destIsExterior);
    void AddInteriorPortalView(const BuildingPortal* portal, const BuildingPortalRef* ref, SPortalExt* ext, TSGrowableArray<CPortalView>* views);
    void RenderThruPortals(uint32_t groupNum, uint32_t fromGroup, CRect& ndcRect, uint32_t depth, int32_t interior);
    void RenderInterior(C44Matrix& mat, C44Matrix& invMat, C3Vector& worldPos, C3Vector& camTarget, const TSGrowableArray<uint32_t>& inGroups);
    bool VectorIntersectPortal(const C3Segment& seg, float* t, uint32_t* groups, BOOL useSphere);
    void RenderThruPortalsExterior(C44Matrix& mat, C44Matrix& invMat, C3Vector& worldPos, C3Vector& camTarget, CRect& ndcRect, int32_t groupNum);
    bool Intersect(C3Vector& start, C3Vector& end, float* distance, uint32_t flags, uint32_t ignoreFlags, uint32_t groupNum, int32_t* hitIndex);
    BuildingMaterial* GetLiquidMaterial(int32_t groupIndex);
    bool QueryLiquidStatus(uint32_t ignoreFlags, const C3Vector& pos, int32_t* liquidType, float* level);
    void QueryLiquidSounds(uint32_t groupIndex, uint32_t fromGroup, uint32_t depth, uint32_t* minDepth, const C3Vector& pos, TSGrowableArray<World::LiquidQueryResult>& results);
    uint16_t BuildLiquidVerts(CMapObjGroup* group, const C44Matrix& matrix, const CImVector* color, int32_t magma, float texCoord1U, const TSGrowableArray<uint8_t>* sharedVerts, uint32_t stride, C3Vector** position, C3Vector** normal, CImVector** vertexColor, C2Vector** texCoord0, C2Vector** texCoord1);
    void BuildLiquidIndices(CMapObjGroup* group, const TSGrowableArray<uint8_t>* sharedVerts, uint16_t** indices, uint16_t baseVertex);
    uint16_t ClipGroupGeometry(CMapObjGroup* group, const C44Matrix& matrix, const CImVector* color, int32_t magma, float texCoord1U, uint32_t stride, C3Vector** position, C3Vector** normal, CImVector** vertexColor, C2Vector** texCoord0, C2Vector** texCoord1, uint16_t** indices, uint16_t baseVertex);
    /// Whether nothing of the batch is in the frusta of its group.
    static bool CullBatch(BuildingBatch* batch);
    private:
    static uint32_t* occluderHeap;

    void ClassifyPortalPlane(const BuildingPortal* portal, SPortalExt* portalExt);
    void TransformPortal(const BuildingPortal* portal, SPortalExt* portalExt);
    void UpdateMaterials();
    void RenderGroupLightmapTex(CMapObjGroup* group, uint32_t frustumCount);
    void RenderGroupColorTex(CMapObjGroup* group, uint32_t frustumCount);
    bool Read(char* fileName);
    void QueryMapObjMinimapGroup(int32_t groupNum, int32_t fromGroup, CAaBox* box, TSStackArray<MINIMAPQUADINFO>* quads, uint32_t maxQuads, int32_t inside, uint32_t flagsMask, uint32_t depth);
    static TSHashTable<CMapObj, HASHKEY_NONE> mapObjHash;
    static RENDER_CALLBACK gRenderCallback;
    static void* gRenderUserParam;
    void CreateMaterial(uint16_t material);
};

extern uint32_t s_portalStamp;
extern CMapObjDef* s_stampedMapObjDef;
// Reserved by CMapObj::Initialize, filled by the MapObjRender.cpp portal passes (inferred).
extern TSGrowableArray<C3Vector> s_portalVerts;
