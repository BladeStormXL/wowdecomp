#ifndef WOW_COMMON_AABSP_H
#define WOW_COMMON_AABSP_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"

class C3Vector;
class CAaBspNode;
struct BuildingGroup;

class CAaBsp {
    public:
    /* 0000 */ const CAaBspNode* rootNode;
    /* 0004 */ const CAaBspNode* nodes;
    /// The faces of the leaves, in the width the group has them: one of the two is null.
    const uint16_t* nodeFaceIndices;
    const uint32_t* nodeFaceIndices32;
    /* 000C */ uint32_t nNodes;
    /* 0010 */ uint32_t nNodeFaceIndices;
    /* 0014 */ uint16_t* faceVertexIndices;
    /* 0018 */ uint32_t nFaceVertexIndices;
    /* 001C */ C3Vector* vertices;
    /* 0020 */ uint32_t nVertices;
    /* 0024 */ uint32_t nodeSize;
    /* 0028 */ uint32_t nodeNext;
    /* 002C */ uint32_t nodeFaceIndicesSize;
    /* 0030 */ uint32_t nodeFaceIndicesNext;
    /* 0034 */ uint16_t* buildFaceIndices;
    /* 0038 */ uint32_t buildFaceIndicesSize;
    /* 003C */ uint32_t buildFaceIndicesNext;
    /* 0040 */ uint32_t treeDepth;
    /* 0044 */ uint32_t avgNodeFaces;
    /* 0048 */ int32_t bFree;
    /* 004C */ CAaBox aaBox;
    /* 0064 */ int32_t unused_0064;

    CAaBsp();
    ~CAaBsp();
    void Clear();
    void Free();
    void Set(const CAaBspNode* nodes, uint32_t nNodes, const uint16_t* nodeFaceIndices, const uint32_t* nodeFaceIndices32, uint32_t nNodeFaceIndices, const CAaBox& aaBox);

    /** A face of a leaf: node.faceStart + i for the i-th one. */
    uint32_t NodeFace(uint32_t at) const {
        return this->nodeFaceIndices32 ? this->nodeFaceIndices32[at] : this->nodeFaceIndices[at];
    }

};

class CAaBspNodeDigest {
    public:
    // m_status; names inferred from the GenerateDigest checks that set them.
    enum STATUS : uint8_t {
        STATUS_OK = 0,
        STATUS_TOO_MANY_FACES = 1,
        STATUS_TOO_MANY_VERTICES = 2,
    };

    /* 0000 */ const CAaBspNode* m_node;
    /* 0004 */ uint8_t m_status; // STATUS
    /* 0005 */ uint8_t unused_0005[1];
    /* 0006 */ uint16_t m_nVertices;
    /* 0008 */ C3Vector m_vertices [450];
    /* 1520 */ uint32_t m_vertexIndices [450];
    /* 18A4 */ uint16_t m_nFaces;
    /* 18A6 */ uint16_t m_faceVertexIndices [900];
    /* 1FAE */ uint16_t m_faceFlags [300];
    /* 2206 */ uint32_t m_faceIndices [300];
    /* 245E */ uint8_t unused_245E[2];
};

class CAaBspDigestCache {
    public:
    static int32_t s_digestReplaceIndex;

    /* 0000 */ const CAaBspNode* m_nodes [1024];
    /* 1000 */ CAaBspNodeDigest m_digests [1024];

    CAaBspDigestCache();
    void GenerateDigest(CAaBspNodeDigest* digest, const CAaBsp& bsp, const CAaBspNode* node, const BuildingGroup& group);
    CAaBspNodeDigest* GetDigest(const CAaBsp& bsp, const CAaBspNode* node, const BuildingGroup& group);
    void RemoveEntry(const CAaBspNode* node);
    void Reset();
};

extern CAaBspDigestCache* g_BspDigestCache;

#endif
