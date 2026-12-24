#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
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
#include "game/world/terrain/TerrainData.h"

struct CFacet;
class CFrustum;
class CMapArea;
class CiRect;
namespace World { class FacetData; }

class C3Ray;
class CM2Lighting;
class CDetailDoodadInst;
class CChunkLiquid;
class CMapChunk;
class CMapChunkDoodadDefLink;
class CMapChunkMapObjDefLink;
class CMapObjDef;
class CMapRenderChunk;
class SI2SoundHandle;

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
    /// The tile of the chunk's area and the chunk's own record in it; the lists below are the chunk's parts of the
    /// tile's lists. All of them live as long as the area.
    const TerrainTile* tile;
    const TerrainChunk* data;
    /// TERRAIN_HEIGHTS_PER_CHUNK heights, relative to topLeftCoords.z.
    const float* height;
    /// Three signed bytes for each height.
    const int8_t* normals;
    /// A colour for each height; null for a chunk without.
    const CImVector* vertexShading;
    /// The baked shadows, a bit a place; null for a chunk without.
    const uint8_t* shadowMap;
    std::span<const TerrainLayer> layers;
    /// What the chunk is called while it lives, for who draws it from memory of its own: TerrainChunkNotices.h.
    uint32_t number;

    void SelectLights(CM2Lighting* lighting) override;

    CMapChunk();
    ~CMapChunk() override;
    void Create(const TerrainTile& tile, const TerrainChunk& data);
    /// Whether a cell of the chunk is a hole.
    bool IsHole(int32_t column, int32_t row) const {
        return TerrainIsHole(this->data->holes, static_cast<uint32_t>(column), static_cast<uint32_t>(row));
    }
    /// The weights of a layer of the chunk that has some: the rows the drawing reads from there on are in the tile.
    const uint8_t* Weights(const TerrainLayer& layer) const {
        return this->tile->weights.data() + layer.weights;
    }
    void CreateBounds();
    int32_t Intersect(int32_t subX, int32_t subY, const C3Ray& ray, float* t);
    /// Makes ready what draws the chunk, alone or with a neighbour.
    void PrepareBatch();
    /// Gives the view the grass of the chunk, when it is near enough.
    void PrepareDetailDoodads();
    void Batch();
    void AllocRenderChunkAndBatch();
    void CullAndBucketChunk();
    void Purge();
    void UpdateLights();
    void GetVertexPosition(int32_t index, C3Vector* pos);
    void ClipBufferUpdate();
    void CreateLiquids();
    void CreateSoundEmitters();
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
    void CreateRefs();
    void CreateVertices(char* buf, int32_t vertexOffset, const C3Vector& offset);
};
