#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include "engine/graphics/device/Types.h"
#include "engine/math/C2Vector.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/geometry/C3Segment.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"
#include "game/world/queries/AaBsp.h"
#include "game/data/Types.h"
#include "engine/math/C2iVector.h"

class CFrustum;
class CWFrustum;
struct BuildingGroup;
struct BuildingGroupLoad;
struct BuildingMaterial;
struct BuildingLiquidVertex;
struct BuildingLiquidTile;

class BspQuery_Segment;
class C2Vector;
class C3Vector;
class C44Matrix;
class CAaBsp;
class CAsyncObject;
struct CGxBuf;
struct CGxPool;
class CImVector;
class CMapObj;
class CMapObjDef;
class CMapObjGroup;
struct BuildingBatch;
struct BuildingLiquidTile;
struct BuildingLiquidVertex;
struct BuildingMaterial;

namespace World {
    struct LiquidQueryResult;
    class FacetData;
    class TriData;
}

// Shared BSP/output-pool status: the BSP out-word is merged directly into TriData.
enum WORLD_TRI_QUERY_STATUS : int32_t {
    TRI_QUERY_STATUS_NONE = 0,
    TRI_QUERY_STATUS_OVERFLOW = 1,
};

// Distinct physical pools; equal counts do not make their capacities interchangeable.
enum WORLD_TRI_POOL_LIMITS : int32_t {
    TRI_QUERY_BATCH_CAPACITY = 32,
    TRI_QUERY_MATRIX_CAPACITY = 32,
    TRI_QUERY_INDEX_CAPACITY = 0xC000,
    TRI_QUERY_FACE_INDEX_CAPACITY = 0x4000,
};

class BspQuery {
    public:
    /// The faces the query looked at, each marked F_COLLIDE_HIT until the query ends, and those it keeps. They grow
    /// with the group: a face number is as wide as the largest group needs.
    static std::vector<uint32_t> testFaces;
    static std::vector<uint32_t> hitFaces;

    int32_t* m_overflowFlags;
    BuildingGroup* m_group;

    ~BspQuery();
    bool RayHitsFace(const C3Ray& ray, uint32_t face, float* t) const;
};

class BspQuery_Segment : public BspQuery {
    public:
    float* hitT; // Caller-owned hit parameter as a segment fraction.
    float origHitT; // Initial caller limit before conversion to ray distance.
    C3Segment seg;
    C3Ray ray;
    float oosegMag; // Reciprocal segment length; converts normalized-ray hit distance to a segment fraction.
    float maxT; // Current hit limit in distance units along the normalized ray.
    const BuildingMaterial* materials;
    int32_t unused_0054;
    uint16_t faceIgnoreFlags;
    uint8_t unused_005A[2];

    BspQuery_Segment(BuildingGroup& group, const C3Segment& seg, float* hitT, uint16_t faceIgnoreFlags, const BuildingMaterial* materials);
    void operator()(uint32_t face);
    bool GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node);
};

template <class T>
struct BspQuery_Volume : public BspQuery {
    const T* m_volume;
    uint16_t m_faceIgnoreFlags;
    uint8_t unused_0016[2];

    void operator()(uint32_t face);
    bool GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node);
};

template <class T>
class CAaBsp_Query {
    public:
    const CAaBsp* m_aaBsp;
    T* m_f;

    void GetFaceIndices(const CAaBspNode* node);
};

template <class T>
class CAaBsp_Query_Segment : public CAaBsp_Query<T> {
    public:
    void GetFaceIndices(uint32_t nodeIndex, const C3Segment& seg, const CAaBox& box);
};

template <class T>
class CAaBsp_Query_AaBox : public CAaBsp_Query<T> {
    public:
    void GetFaceIndices(uint32_t nodeIndex, const CAaBox& query, const CAaBox& bounds);
};

class CGxVertexPNC2T2 {
    public:
    C3Vector m_position;
    C3Vector m_normal;
    CImVector m_color [2];
    C2Vector m_texture [2];
};

class CGxVertexPNCT {
    public:
    C3Vector m_position;
    C3Vector m_normal;
    CImVector m_color;
    C2Vector m_texture;
};

class CMapObjOccluder {
    public:
    uint32_t m_memHandle;
    C3Vector m_start;
    C3Vector m_end;
    /// The height of the foot of the wall, in the building.
    float m_bottom;
    TSLink<CMapObjOccluder> m_link;
};

class VBBList {
    public:
    class Block {
        public:
        TSLink<VBBList::Block> link;
        float unused_0008;
        uint32_t offset;
        uint32_t capacity;
        CGxPool* bufPool;
        CGxBuf* buf;
        VBBList::Block** clientPtr;

        void Set(uint32_t itemSize, uint32_t itemCount, uint32_t offset);
    };

    int32_t singlePool;
    EGxPoolTarget target;
    EGxPoolUsage usage;
    CGxPool* pool;
    TSExplicitList<VBBList::Block, offsetof(VBBList::Block, link)> unk_0010;
    TSExplicitList<VBBList::Block, offsetof(VBBList::Block, link)> unk_001C;

    void Destroy();
    VBBList::Block* AllocBlock();
    void AllocVBB(VBBList::Block** slot, uint32_t itemSize, uint32_t itemCount);
    void FreeVBB(VBBList::Block* block);
    void AssignBlock(VBBList::Block* block, VBBList::Block** slot, uint32_t itemSize, uint32_t itemCount);
};

class CMapObjGroup {
    friend class CMapObj; // (inferred) uses AsyncPostloadCallback, Create, Destroy
    public:
    // Liquid vertex-cull scratch limit, separate from the BSP face-buffer count.
    enum LiquidQueryLimits : int32_t {
        LIQUID_CULL_VERTEX_LIMIT = 0x2000,
    };


    // Runtime word at +0x198; separate from the WMO group file flags.
    // Init clears only the low state nibble; Clear removes only LOADED.
    enum RUNTIME_FLAGS : uint32_t {
        LOADED = 1,
        TRANS_VERTEX_ATTENUATION_HANDLED = 0x2,
        ALL_BATCHES_OPAQUE = 0x4,
        EXTENDED_VERTEX_FORMAT = 0x8,
        RUNTIME_STATE_MASK = 0xF,
    };

    bool IsLoaded() const {
        return (this->runtimeFlags & RUNTIME_FLAGS::LOADED) != 0;
    }

    bool QueryLighting(const C3Vector& point, uint32_t face, uint32_t doodadSet, CImVector* color, uint8_t* flag);

    static VBBList indexVBList;
    static VBBList vertexVBList;

    static void Initialize();

    int32_t objectIndex;
    VBBList::Block* vertsBlock;
    /// Of a newer building: what a few of its surfaces read beside vertsBlock (BuildingLayersVertex). Null until one of them is drawn.
    VBBList::Block* layersBlock;
    /// For the programs of the newer client, of a newer building with doors or of a stock one: PrepareFirstColors, PrepareStockColors.
    VBBList::Block* firstColorsBlock;
    VBBList::Block* transparencyVertsBlock;
    VBBList::Block* indicesBlock;
    VBBList::Block* liquidVertsBlock;
    VBBList::Block* liquidIndicesBlock;
    float timer;
    CGxBatch liquidBatch;
    uint32_t flags;
    CAaBox bbox;
    float distToCamera;
    int32_t portalStart;
    int32_t portalCount;
    uint8_t fogs [4];
    uint16_t transBatchCount;
    uint16_t intBatchCount;
    uint16_t extBatchCount;
    uint8_t unused_0062[2];
    CAaBsp aaBsp;
    int32_t unkFlags;
    int32_t unused_00D0;
    int32_t minimapTag;
    const char* groupName;
    /// What the group file holds. Never null: empty until the file is read and attached.
    std::unique_ptr<BuildingGroup> data;
    /// What the lamps of a newer building give each vertex (BuildingLampColors): empty where none reaches one. It is made with the
    /// group, off the main thread, and kept: the buffers go when the group is out of sight for a while, and the main thread fills them again.
    std::vector<CImVector> lampColors;
    /// Of a newer building: the first colours of the vertices between inside and outside as the file gives them. CMapObj::AttenTransVerts
    /// changes those of the group, for the programs of the client. They are the first of the list, and most groups have none.
    std::vector<CImVector> doorColors;
    /// The read in progress, while asyncObject is set.
    BuildingGroupLoad* load;
    int32_t liquidVBRefCount;
    C2iVector liquidVerts;
    C2iVector liquidTiles;
    C3Vector liquidCorner;
    uint16_t liquidMaterialId;
    uint8_t unused_0132[2];
    float liquidHeight;
    float liquidMaxHeight;

    private:
    int32_t liquidType;
    int32_t numSharedTiles;

    public:
    CMapObj* parent;
    float unused_0190;
    CAsyncObject* asyncObject;
    uint32_t runtimeFlags; // RUNTIME_FLAGS
    uint32_t indexMin;
    uint32_t indexMax;
    uint32_t vertexMin;
    uint32_t vertexMax;
    TSExplicitList<CMapObjOccluder, offsetof(CMapObjOccluder, m_link)> m_occluderList;
    TSLink<CMapObjGroup> asyncLoadLink;
    /**
     * The lower levels of detail of a group of a newer building, from level 1 on: null until one is asked for. They are only drawn, in the
     * picture and in the maps of the shadows. This group stays, whatever is drawn: what collides, is clicked, lights and stands in it is its
     * own. One that is loaded and has no vertex was refused.
     */
    std::vector<std::unique_ptr<CMapObjGroup>> levels;
    /// Of a lower level: the group it belongs to. Else null.
    const CMapObjGroup* whole = nullptr;
    /// Of a lower level: all its textures were there once, and it can be drawn. It holds them from then on.
    bool hasTextures = false;

    CMapObjGroup();
    ~CMapObjGroup();
    void Init();
    void Clear();
    void FreeVB();
    void AllocVB();
    void AllocLiquidVB(EGxVertexBufferFormat format, uint32_t vertexCount, uint32_t indexCount, CGxBatch** batch);
    void FreeLiquidVB();
    void SetIndexVB();
    void SetVertexVB();
    void SetTransparencyVB();
    /**
     * The vertices and the indices, filled, for a draw that names its buffers.
     *
     * @return false when there is no memory for them
     */
    bool PrepareBuffers(CGxBuf*& vertices, CGxBuf*& indices);
    /**
     * The second stream of the vertices, a BuildingLayersVertex each. A group makes it when the first surface that reads it is drawn,
     * and most never do.
     *
     * @return false when there is no memory for it
     */
    bool PrepareLayers(CGxBuf*& layers);
    /**
     * The first colours of all vertices as the file gives them, a colour each.
     *
     * @param[out] colors  null where those of PrepareBuffers are the same
     * @return             false when there is no memory for them
     */
    bool PrepareFirstColors(CGxBuf*& colors);
    /**
     * The same of a group of a stock building, as the programs of the newer client expect them (StockBuildingLight): those of PrepareBuffers
     * stay as the programs of the game do. Once the group is faded toward its doors.
     *
     * @return null when there is no memory for them
     */
    CGxBuf* PrepareStockColors();
    /// Has the vertices of PrepareBuffers and SetVertexVB in GxVBF_PNC2T2 from now on, whatever the materials of the group ask for: the
    /// programs of the game draw both formats alike.
    void UseTwoColors();
    bool GetTris(const CWFrustum& frustum, uint32_t flags, uint16_t faceIgnoreFlags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool GetTris(const C3Segment& seg, float* dist, uint32_t flags, uint16_t faceIgnoreFlags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool GetTris(const CAaBox& box, uint32_t flags, uint16_t faceIgnoreFlags, World::TriData* triData, CMapObjDef* mapObjDef);
    static void SetLighting(CMapObjGroup* group, uint32_t mode);
    bool Intersect(C3Segment& seg, float* dist, uint32_t flags, uint16_t faceIgnoreFlags, int32_t* hitIndex);
    bool GetFacesForLinking(C3Segment& seg, float* t0, int32_t* face0, float* t1, int32_t* face1);
    bool QueryLiquid(const C3Vector& pos, int32_t* liquidType, float* level);
    void QueryLiquidSounds(const C3Vector& pos, TSGrowableArray<World::LiquidQueryResult>& results);
    int32_t GetLiquidType() const;
    uint32_t GetNumSharedTiles();
    bool GetLiquidTris(const CAaBox& box, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool GetLiquidTris(const CFrustum& frustum, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool GetLiquidFacets(const CAaBox& box, uint32_t flags, World::FacetData* facets, CMapObjDef* mapObjDef);
    bool VectorIntersectLiquid(const C3Segment& seg, float* t, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef);
    bool VectorIntersectLiquidTiles(const C3Segment& seg, float* t, uint32_t flags, uint32_t* tileCount, uint8_t* tiles, World::TriData* triData, CMapObjDef* mapObjDef);

    private:
    static void AsyncFailedCallback(CAsyncObject* object);
    void UploadIndexBuffer(CGxBuf* buf);
    void FillVertexVB(CGxBuf* buf, EGxVertexBufferFormat format);
    void FillLayers(CGxBuf* buf) const;
    void FillFirstColors(CGxBuf* buf) const;
    void FillTransparencyVB(CGxBuf* buf);
    void HandleAntiportal();
    int32_t FindLiquidType() const;
    int32_t GetLiquidType(uint32_t groupLiquid) const;
    void GetTrisFromQuery(World::TriData* triData, BspQuery& q, CMapObjDef* mapObjDef, uint32_t statusFlags);
    void VectorIntersectLiquidSX(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles);
    void VectorIntersectLiquidSY(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles);
    void VectorIntersectLiquidDX(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles);
    void VectorIntersectLiquidDY(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles);

    public:

    private:
    static void Destroy();
    static void AsyncPostloadCallback(void* arg);
    void Attach(std::unique_ptr<BuildingGroup> read);
    /// The same for a lower level, which has nothing of its own but what is drawn.
    void AttachLevel(std::unique_ptr<BuildingGroup> read);
    /// What the batches of the group say of how it is drawn.
    void AttachBatches();
    static void ParseCallback(void* arg);
    void CancelLoad();

    public:
    void CopyIndices(void* buffer) const;

    /** The first texture coordinates of a vertex; zero for a group whose file has none. */
    C2Vector TexCoord(uint32_t vertex) const;

    int32_t FaceCount() const;
    int32_t IndexCount() const;
    int32_t VertexCount() const;
    int32_t BatchCount() const;
    int32_t LightRefCount() const;
    int32_t DoodadRefCount() const;
};


namespace World {
    class TriData {
        public:
        struct Batch {
            const C44Matrix* matrix;
            const C3Vector* vertices;
            const C3Vector* normalList;
            const float* heights;
            const uint16_t* vertexIndices;
            uint32_t* faceIndices;
            uint16_t indexCount;
            uint16_t faceCount;
            uint16_t minVertexIndex;
            uint16_t maxVertexIndex;
            CMapObjDef* def;

            uint16_t GetVertexIndex(uint32_t i) const { // (inferred)
                STORM_ASSERT(vertexIndices);
                STORM_ASSERT(i < indexCount);
                return this->vertexIndices[i];
            }

            const C3Vector& GetVertex(uint16_t i) const { // (inferred)
                STORM_ASSERT(vertices);
                return this->vertices[i];
            }

            float GetHeight(uint16_t i) const { // (inferred)
                STORM_ASSERT(heights);
                return this->heights[i];
            }
        };

        static uint32_t statusFlags;
        static uint32_t nBatches;
        static uint32_t faceIndexCursor;
        static uint32_t indexCursor;
        static uint32_t matrixPoolCount;
        static uint32_t faceIndexPool[WORLD_TRI_POOL_LIMITS::TRI_QUERY_FACE_INDEX_CAPACITY];
        static uint16_t indexPool[WORLD_TRI_POOL_LIMITS::TRI_QUERY_INDEX_CAPACITY];
        static Batch batches[WORLD_TRI_POOL_LIMITS::TRI_QUERY_BATCH_CAPACITY];
        static C44Matrix matrixPool[WORLD_TRI_POOL_LIMITS::TRI_QUERY_MATRIX_CAPACITY];

        static const Batch& GetBatch(uint32_t b) { // (inferred)
            STORM_ASSERT(b < nBatches);
            return batches[b];
        }

        static Batch* AllocBatch();
        static Batch* __stdcall AllocBatch(uint32_t indexCount, uint32_t faceCount);
        static uint16_t* __stdcall AllocIndices(uint32_t count);

        // INLINED: empties the shared query pools before a new triangle query.
        static void ResetPools() {
            statusFlags = WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_NONE;
            nBatches = 0;
            faceIndexCursor = 0;
            indexCursor = 0;
            matrixPoolCount = 0;
        }
    };
}


template <class T>
void CAaBsp_Query<T>::GetFaceIndices(const CAaBspNode* node) {
    if (this->m_f->GetFaceIndicesUsingCache(*this->m_aaBsp, node)) {
        return;
    }

    for (uint32_t i = 0; i < node->nFaces; i++) {
        (*this->m_f)(this->m_aaBsp->NodeFace(node->faceStart + i));
    }
}

template <class T>
void CAaBsp_Query_Segment<T>::GetFaceIndices(uint32_t nodeIndex, const C3Segment& seg, const CAaBox& box) {
    // A group that holds no tree has no face to give.
    if (nodeIndex >= this->m_aaBsp->nNodes) {
        return;
    }

    const CAaBspNode* node = &this->m_aaBsp->nodes[nodeIndex];

    if (!node) {
        return;
    }

    if (node->flags & CAaBspNode::Flag_Leaf) {
        this->CAaBsp_Query<T>::GetFaceIndices(node);
        return;
    }

    uint32_t axis = node->flags & CAaBspNode::Flag_AxisMask;
    const float* segB = &seg.start.x;
    const float* segT = &seg.end.x;
    const float* boxB = &box.b.x;
    const float* boxT = &box.t.x;

    if (!(segB[axis] - boxB[axis] >= -0.01f || segT[axis] - boxB[axis] >= -0.01f)) {
        return;
    }

    if (!(boxT[axis] - segB[axis] >= 0.01f || boxT[axis] - segT[axis] >= 0.01f)) {
        return;
    }

    CAaBox posBox = box;
    (&posBox.b.x)[axis] = node->planeDist;
    CAaBox negBox = box;
    (&negBox.t.x)[axis] = node->planeDist;

    float distB = segB[axis] - node->planeDist;
    float distT;

    if ((distB >= -0.01f && distB <= 0.01f) || ((distT = segT[axis] - node->planeDist) >= -0.01f && distT <= 0.01f)) {
        if (node->posChild != CAaBspNode::Flag_NoChild) {
            this->GetFaceIndices(node->posChild, seg, posBox);
        }

        if (node->negChild != CAaBspNode::Flag_NoChild) {
            this->GetFaceIndices(node->negChild, seg, negBox);
        }

        return;
    }

    if (distB > 0.01f && distT > 0.01f) {
        if (node->posChild != CAaBspNode::Flag_NoChild) {
            this->GetFaceIndices(node->posChild, seg, posBox);
        }

        return;
    }

    if (distB < -0.01f && distT < -0.01f) {
        if (node->negChild != CAaBspNode::Flag_NoChild) {
            this->GetFaceIndices(node->negChild, seg, negBox);
        }

        return;
    }

    C3Vector split = seg.Lerp(distB / (distB - distT));
    C3Segment part;

    if (distB <= 0.0f) {
        if (node->negChild != CAaBspNode::Flag_NoChild) {
            part.start = seg.start;
            part.end = split;
            this->GetFaceIndices(node->negChild, part, negBox);
        }

        if (node->posChild != CAaBspNode::Flag_NoChild) {
            part.start = split;
            part.end = seg.end;
            this->GetFaceIndices(node->posChild, part, posBox);
        }
    } else {
        if (node->posChild != CAaBspNode::Flag_NoChild) {
            part.start = seg.start;
            part.end = split;
            this->GetFaceIndices(node->posChild, part, posBox);
        }

        if (node->negChild != CAaBspNode::Flag_NoChild) {
            part.start = split;
            part.end = seg.end;
            this->GetFaceIndices(node->negChild, part, negBox);
        }
    }
}

template <class T>
void CAaBsp_Query_AaBox<T>::GetFaceIndices(uint32_t nodeIndex, const CAaBox& query, const CAaBox& bounds) {
    if (nodeIndex >= this->m_aaBsp->nNodes) {
        return;
    }

    const CAaBspNode* node = &this->m_aaBsp->nodes[nodeIndex];

    if (node->flags & CAaBspNode::Flag_Leaf) {
        this->CAaBsp_Query<T>::GetFaceIndices(node);
        return;
    }

    uint32_t axis = node->flags & CAaBspNode::Flag_AxisMask;
    const float* queryB = &query.b.x;
    const float* queryT = &query.t.x;
    const float* boundsB = &bounds.b.x;
    const float* boundsT = &bounds.t.x;

    if (boundsB[axis] > queryT[axis] || boundsT[axis] < queryB[axis]) {
        return;
    }

    CAaBox posBounds = bounds;
    (&posBounds.b.x)[axis] = node->planeDist;
    CAaBox negBounds = bounds;
    (&negBounds.t.x)[axis] = node->planeDist;

    if (node->planeDist < queryB[axis]) {
        if (node->posChild != CAaBspNode::Flag_NoChild) {
            this->GetFaceIndices(node->posChild, query, posBounds);
        }

        return;
    }

    if (node->planeDist > queryT[axis]) {
        if (node->negChild != CAaBspNode::Flag_NoChild) {
            this->GetFaceIndices(node->negChild, query, negBounds);
        }

        return;
    }

    if (node->posChild != CAaBspNode::Flag_NoChild) {
        CAaBox part = query;
        (&part.b.x)[axis] = node->planeDist;
        this->GetFaceIndices(node->posChild, part, posBounds);
    }

    if (node->negChild != CAaBspNode::Flag_NoChild) {
        CAaBox part = query;
        (&part.t.x)[axis] = node->planeDist;
        this->GetFaceIndices(node->negChild, part, negBounds);
    }
}
