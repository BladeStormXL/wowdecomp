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
    const CAaBspNode* rootNode;
    const CAaBspNode* nodes;
    /// The faces of the leaves, in the width the group has them: one of the two is null.
    const uint16_t* nodeFaceIndices;
    const uint32_t* nodeFaceIndices32;
    uint32_t nNodes;
    uint32_t nNodeFaceIndices;
    uint16_t* faceVertexIndices;
    uint32_t nFaceVertexIndices;
    C3Vector* vertices;
    uint32_t nVertices;
    uint32_t nodeSize;
    uint32_t nodeNext;
    uint32_t nodeFaceIndicesSize;
    uint32_t nodeFaceIndicesNext;
    uint16_t* buildFaceIndices;
    uint32_t buildFaceIndicesSize;
    uint32_t buildFaceIndicesNext;
    uint32_t treeDepth;
    uint32_t avgNodeFaces;
    int32_t bFree;
    CAaBox aaBox;
    int32_t unused_0064;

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

    const CAaBspNode* m_node;
    uint8_t m_status; // STATUS
    uint8_t unused_0005[1];
    uint16_t m_nVertices;
    C3Vector m_vertices [450];
    uint32_t m_vertexIndices [450];
    uint16_t m_nFaces;
    uint16_t m_faceVertexIndices [900];
    uint16_t m_faceFlags [300];
    uint32_t m_faceIndices [300];
    uint8_t unused_245E[2];
};

class CAaBspDigestCache {
    public:
    static int32_t s_digestReplaceIndex;

    const CAaBspNode* m_nodes [1024];
    CAaBspNodeDigest m_digests [1024];

    CAaBspDigestCache();
    void GenerateDigest(CAaBspNodeDigest* digest, const CAaBsp& bsp, const CAaBspNode* node, const BuildingGroup& group);
    CAaBspNodeDigest* GetDigest(const CAaBsp& bsp, const CAaBspNode* node, const BuildingGroup& group);
    void RemoveEntry(const CAaBspNode* node);
    void Reset();
};

extern CAaBspDigestCache* g_BspDigestCache;

#endif
