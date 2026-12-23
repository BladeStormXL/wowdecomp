#ifndef WOW_SOURCE_WORLDCLIENT_CMAPCHUNK_H
#define WOW_SOURCE_WORLDCLIENT_CMAPCHUNK_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C2Vector.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "engine/base/BitArray.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/map/MapDefs.h"
#include "engine/math/C2iVector.h"
#include "engine/math/CRange.h"
#include "game/world/buildings/MapObjGroup.h"

struct CFacet;
class CFrustum;
class CMapArea;
class CiRect;
namespace World { class FacetData; }
struct SIffChunk;

class C3Ray;
class CM2Lighting;
class CDetailDoodadInst;
class CChunkLiquid;
class CMapChunk;
class CMapChunkDoodadDefLink;
class CMapChunkMapObjDefLink;
class CMapObjDef;
class CMapRenderChunk;
class CWSoundEmitter;
class SI2SoundHandle;
struct SMChunk;
struct SMLayer;
struct SMLiquidChunk;

class CGxVertexPN { // GxVBF_PN: interleaved position and normal, 24 bytes per vertex.
    public:
    C3Vector p;
    C3Vector n;
};

class CGxVertexPNC { // GxVBF_PNC: position/normal followed by packed BGRA color, 28 bytes per vertex.
    public:
    C3Vector m_position;
    C3Vector m_normal;
    CImVector m_color;
};

class CMapChunkMapObjDefLink {
    public:
    uint32_t m_objectIndex;
    CMapObjDef* m_owner;
    CMapChunk* m_ref;
    TSLink<CMapChunkMapObjDefLink> m_refLink;
    TSLink<CMapChunkMapObjDefLink> m_ownerLink;
};

class CMapChunk : public CMapBaseObj {
    friend class CMapRenderChunk; // (inferred) uses CreateVertices
    public:
    static float s_geoToTex;
    static C3Vector vertexList[TERRAIN_CHUNK_VERTEX_COUNT];
    static int32_t farCornerIndex;
    static int32_t nearCornerIndex;
    static const int32_t cornerVertexIndex[4];

    static void Destroy();
    static void Initialize();
    static void InitializeVertexGrid();
    static bool CanMergeChunkLayers(CMapChunk* chunkA, CMapChunk* chunkB);

    C2iVector aIndex;
    C2iVector sOffset;
    C2iVector cOffset;
    CAaSphere sphere;
    CAaBox bbox;
    CAaBox liquidBounds;
    C3Vector topLeftCoords;
    float distToCamera;
    CAaBox bbox2;
    CDetailDoodadInst* detailDoodadInst;
    CMapRenderChunk* m_renderChunk;
    int32_t bLoaded;
    int32_t areaId;
    TSLink<CMapChunk> link;
    TSLink<CMapChunk> sortListLink;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > doodadDefLinkList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > mapObjDefLinkList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > entityLinkList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > lightLinkList;
    TSList<SI2SoundHandle, TSGetExplicitLink<SI2SoundHandle> > soundHandleList;
    TSExplicitList<CChunkLiquid, offsetof(CChunkLiquid, chunkLink)> liquidsList;
    uint8_t* chunkInfoBeginPtr;
    SMChunk* header;
    uint16_t* predTex;
    uint8_t* noEffectDoodad;
    float* height;
    uint32_t* vertexShading;
    int8_t* normals;
    uint8_t* shadowMap;
    SMLayer* layers;
    uint8_t* additionalShadowmap;
    uint8_t* mcrfPtr;
    SMLiquidChunk* liquid;
    CWSoundEmitter* soundEmitters;
    CBitArray deepBits;
    CBitArray fishableBits;

    virtual void SelectLights(CM2Lighting* lighting);

    CMapChunk();
    ~CMapChunk() override;
    void Create(SIffChunk* data, bool firstUse);
    void ProcessIffChunks(bool firstUse);
    void CreateBounds();
    int32_t Intersect(int32_t subX, int32_t subY, const C3Ray& ray, float* t);
    void RenderPrep();
    void Batch();
    void AllocRenderChunkAndBatch();
    void CullAndBucketChunk();
    void Purge();
    void UpdateLights();
    void GetVertexPosition(int32_t index, C3Vector* pos);
    void ClipBufferUpdate();
    void CreateLiquids(bool firstUse);
    void CreateSoundEmitters(bool firstUse);
    void CreateDetailDoodads();
    int32_t LoadDetailDoodadModels();
    void GetLiquidBounds(CAaBox& box) const;
    bool GetLiquidHeight(const C2Vector& pos, float* height) const;
    int16_t CreateIndices(char* buf, int32_t offset);
    void CreateIndices(uint16_t* buf, CGxBatch* batch);
    void CreateVerticesLocal(CGxVertexPN* buf);
    void CreateVerticesLocal(CGxVertexPNC* buf);
    void CreateVerticesWorld(CGxVertexPN* buf, const C3Vector& offset);
    void CreateVerticesWorld(CGxVertexPNC* buf, const C3Vector& offset);
    void Intersect(CiRect* rect, CAaBox* box, TSGrowableArray<CFacet>* facets);
    void Intersect(CiRect* rect, const CFrustum* frustum, TSGrowableArray<CFacet>* facets);

    private:
    void CreateRefs(CMapArea* area, uint32_t* ref, uint32_t doodadCnt, uint32_t mapObjCnt);
    void CreateVertices(char* buf, int32_t vertexOffset, const C3Vector& offset);
};

class CWSoundEmitter {
    public:
    uint32_t entryId;
    C3Vector position;
    C3Vector size;
};

struct SLTiles {
    uint8_t m_tiles [LIQUID_TILES_PER_CHUNK_AXIS][LIQUID_TILES_PER_CHUNK_AXIS];
};

struct SWVert {
    uint8_t depth;
    uint8_t flow0Pct;
    uint8_t flow1Pct;
    uint8_t filler;
    float height;
};

struct SOVert {
    uint8_t depth;
    uint8_t foam;
    uint8_t wet;
    uint8_t filler;
};

struct SMVert {
    uint16_t s;
    uint16_t t;
    float height;
};

// 0.5.3 symbols describe these overlapping legacy MCLQ vertex views.
// The 3.3.5 reader retains their eight-byte stride, including for ocean data.
struct SLVert {
    union {
        SWVert m_waterVert;
        SOVert m_oceanVert;
        SMVert m_magmaVert;
    };
};

struct SMChunk {
    // MCNK flags tested by the client.
    enum FLAGS : uint32_t {
        NONE = 0x0,
        HAS_SHADOW_MAP = 0x1,
        IMPASSABLE = 0x2,
        // Legacy MCLQ liquids, in LiquidType order 1..4.
        LIQUID_WATER = 0x4,
        LIQUID_OCEAN = 0x8,
        LIQUID_MAGMA = 0x10,
        LIQUID_SLIME = 0x20,
        DO_NOT_FIX_ALPHA_MAP = 0x8000,
    };

    uint32_t flags; // FLAGS
    uint32_t indexX;
    uint32_t indexY;
    uint32_t nLayers;
    uint32_t nDoodadRefs;
    uint32_t ofsHeight;
    uint32_t ofsNormal;
    uint32_t ofsLayer;
    uint32_t ofsRefs;
    uint32_t ofsAlpha;
    uint32_t sizeAlpha;
    uint32_t ofsShadow;
    uint32_t sizeShadow;
    uint32_t areaid;
    uint32_t nMapObjRefs;
    uint16_t holes;
    uint16_t unused_003E;
    // 0.5.3 names; 3.3.5 reads eight WORD selector rows and eight BYTE suppression rows.
    uint16_t predTex [8];
    uint8_t noEffectDoodad [8];
    uint32_t ofsSndEmitters;
    uint32_t nSndEmitters;
    uint32_t ofsLiquid;
    uint32_t sizeLiquid;
    C3Vector position;
    uint32_t ofsMCCV;
    uint32_t unused1;
    uint32_t unused2;
};

struct SWFlowv {
    CAaSphere sphere;
    C3Vector dir;
    float velocity;
    float amplitude;
    float frequency;
};

// Legacy MCLQ payload: the data prefix of 0.5.3 CChunkLiquid, without its runtime links.
struct SMLiquidChunk {
    CRange m_height;
    SLVert m_verts [LIQUID_VERTEX_COUNT_PER_CHUNK];
    SLTiles m_tiles;
    uint32_t m_nFlowvs;
    SWFlowv m_flowvs [2];
};

#endif
