#ifndef WOW_SOURCE_WORLDCLIENT_MAPOBJGROUP_H
#define WOW_SOURCE_WORLDCLIENT_MAPOBJGROUP_H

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

    /* 0000 */ int32_t* m_overflowFlags;
    BuildingGroup* m_group;

    ~BspQuery();
    bool RayHitsFace(const C3Ray& ray, uint32_t face, float* t) const;
};

class BspQuery_Segment : public BspQuery {
    public:
    /* 0010 */ float* hitT; // Caller-owned hit parameter as a segment fraction.
    /* 0014 */ float origHitT; // Initial caller limit before conversion to ray distance.
    /* 0018 */ C3Segment seg;
    /* 0030 */ C3Ray ray;
    /* 0048 */ float oosegMag; // Reciprocal segment length; converts normalized-ray hit distance to a segment fraction.
    /* 004C */ float maxT; // Current hit limit in distance units along the normalized ray.
    /* 0050 */ const BuildingMaterial* materials;
    /* 0054 */ int32_t unused_0054;
    /* 0058 */ uint16_t faceIgnoreFlags;
    /* 005A */ uint8_t unused_005A[2];

    BspQuery_Segment(BuildingGroup& group, const C3Segment& seg, float* hitT, uint16_t faceIgnoreFlags, const BuildingMaterial* materials);
    void operator()(uint32_t face);
    bool GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node);
};

template <class T>
struct BspQuery_Volume : public BspQuery {
    /* 0010 */ const T* m_volume;
    /* 0014 */ uint16_t m_faceIgnoreFlags;
    /* 0016 */ uint8_t unused_0016[2];

    void operator()(uint32_t face);
    bool GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node);
};

template <class T>
class CAaBsp_Query {
    public:
    /* 0000 */ const CAaBsp* m_aaBsp;
    /* 0004 */ T* m_f;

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
    /* 0000 */ C3Vector m_position;
    /* 000C */ C3Vector m_normal;
    /* 0018 */ CImVector m_color [2];
    /* 0020 */ C2Vector m_texture [2];
};

class CGxVertexPNCT {
    public:
    /* 0000 */ C3Vector m_position;
    /* 000C */ C3Vector m_normal;
    /* 0018 */ CImVector m_color;
    /* 001C */ C2Vector m_texture;
};

class CMapObjOccluder {
    public:
    /* 0000 */ uint32_t m_memHandle;
    /* 0004 */ C3Vector m_start;
    /* 0010 */ C3Vector m_end;
    /* 001C */ TSLink<CMapObjOccluder> m_link;
};

class VBBList {
    public:
    class Block {
        public:
        /* 0000 */ TSLink<VBBList::Block> link;
        /* 0008 */ float unused_0008;
        /* 000C */ uint32_t offset;
        /* 0010 */ uint32_t capacity;
        /* 0014 */ CGxPool* bufPool;
        /* 0018 */ CGxBuf* buf;
        /* 001C */ VBBList::Block** clientPtr;

        void Set(uint32_t itemSize, uint32_t itemCount, uint32_t offset);
    };

    /* 0000 */ int32_t singlePool;
    /* 0004 */ EGxPoolTarget target;
    /* 0008 */ EGxPoolUsage usage;
    /* 000C */ CGxPool* pool;
    /* 0010 */ TSExplicitList<VBBList::Block, offsetof(VBBList::Block, link)> unk_0010;
    /* 001C */ TSExplicitList<VBBList::Block, offsetof(VBBList::Block, link)> unk_001C;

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

    bool QueryLighting(const C3Vector& point, uint32_t face, CImVector* color, uint8_t* flag);

    static VBBList indexVBList;
    static VBBList vertexVBList;

    static void Initialize();

    /* 0000 */ int32_t objectIndex;
    /* 0004 */ VBBList::Block* vertsBlock;
    /* 0008 */ VBBList::Block* transparencyVertsBlock;
    /* 000C */ VBBList::Block* indicesBlock;
    /* 0010 */ VBBList::Block* liquidVertsBlock;
    /* 0014 */ VBBList::Block* liquidIndicesBlock;
    /* 0018 */ float timer;
    /* 0020 */ CGxBatch liquidBatch;
    /* 0030 */ uint32_t flags;
    /* 0034 */ CAaBox bbox;
    /* 004C */ float distToCamera;
    /* 0050 */ int32_t portalStart;
    /* 0054 */ int32_t portalCount;
    /* 0058 */ uint8_t fogs [4];
    /* 005C */ uint16_t transBatchCount;
    /* 005E */ uint16_t intBatchCount;
    /* 0060 */ uint16_t extBatchCount;
    /* 0062 */ uint8_t unused_0062[2];
    /* 0064 */ CAaBsp aaBsp;
    /* 00CC */ int32_t unkFlags;
    /* 00D0 */ int32_t unused_00D0;
    /* 00D4 */ int32_t minimapTag;
    /* 00D8 */ const char* groupName;
    /// What the group file holds. Never null: empty until the file is read and attached.
    std::unique_ptr<BuildingGroup> data;
    /// The read in progress, while asyncObject is set.
    BuildingGroupLoad* load;
    /* 0110 */ int32_t liquidVBRefCount;
    /* 0114 */ C2iVector liquidVerts;
    /* 011C */ C2iVector liquidTiles;
    /* 0124 */ C3Vector liquidCorner;
    /* 0130 */ uint16_t liquidMaterialId;
    /* 0132 */ uint8_t unused_0132[2];
    /* 013C */ float liquidHeight;
    /* 0140 */ float liquidMaxHeight;

    private:
    /* 0144 */ int32_t liquidType;
    /* 0148 */ int32_t numSharedTiles;

    public:
    /* 018C */ CMapObj* parent;
    /* 0190 */ float unused_0190;
    /* 0194 */ CAsyncObject* asyncObject;
    /* 0198 */ uint32_t runtimeFlags; // RUNTIME_FLAGS
    /* 019C */ uint32_t indexMin;
    /* 01A0 */ uint32_t indexMax;
    /* 01A4 */ uint32_t vertexMin;
    uint32_t vertexMax;
    /* 01A8 */ TSExplicitList<CMapObjOccluder, offsetof(CMapObjOccluder, m_link)> m_occluderList;
    /* 01B4 */ TSLink<CMapObjGroup> asyncLoadLink;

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
    static void ParseCallback(void* arg);
    void CancelLoad();

    public:
    void CopyIndices(void* buffer) const;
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
            /* 0000 */ const C44Matrix* matrix;
            /* 0004 */ const C3Vector* vertices;
            /* 0008 */ const C3Vector* normalList;
            /* 000C */ const float* heights;
            /* 0010 */ const uint16_t* vertexIndices;
            /* 0014 */ uint32_t* faceIndices;
            /* 0018 */ uint16_t indexCount;
            /* 001A */ uint16_t faceCount;
            /* 001C */ uint16_t minVertexIndex;
            /* 001E */ uint16_t maxVertexIndex;
            /* 0020 */ CMapObjDef* def;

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


// VERIFY: d3f8a7cc auto
// OFFSET: [0x007C9A00<BspQuery_Segment>, 0x007C9A60, 0x007C9AB0, 0x007CA8C0<BspQuery_Volume<CAaBox>>]
template <class T>
void CAaBsp_Query<T>::GetFaceIndices(const CAaBspNode* node) {
    if (this->m_f->GetFaceIndicesUsingCache(*this->m_aaBsp, node)) {
        return;
    }

    for (uint32_t i = 0; i < node->nFaces; i++) {
        (*this->m_f)(this->m_aaBsp->NodeFace(node->faceStart + i));
    }
}

// VERIFY: b715a408 manual
// OFFSET: [0x007CA180<BspQuery_Segment>, 0x007CA600<BspQuery_SegmentLink>]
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

// VERIFY: 1ae93370 auto
// OFFSET: [0x007CA440<BspQuery_Volume<CWFrustum>>, 0x007CA920<BspQuery_Volume<CAaBox>>]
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

#endif
