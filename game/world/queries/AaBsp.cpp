#include "game/world/buildings/BuildingData.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "game/world/queries/AaBsp.h"
#include "game/data/Types.h"
#include "game/world/map/Types.h"
#include "engine/storm/storm.h"

// STATIC: 0x00CDD7A0
CAaBspDigestCache* g_BspDigestCache;

// STATIC: 0x00CDF7BC
int32_t CAaBspDigestCache::s_digestReplaceIndex;

// VERIFY: d3f1a428 auto
// OFFSET: 0x0079ADC0
void CAaBsp::Set(const CAaBspNode* nodeList, uint32_t nNodes, const uint16_t* faceIndices, const uint32_t* faceIndices32, uint32_t nFaceIndices, const CAaBox& box) {
    STORM_ASSERT(nodeList);
    STORM_ASSERT(faceIndices || faceIndices32);

    this->nodes = nodeList;
    this->rootNode = nodeList;
    this->nNodes = nNodes;
    this->nNodeFaceIndices = nFaceIndices;
    this->bFree = 0;
    this->nodeFaceIndices = faceIndices;
    this->nodeFaceIndices32 = faceIndices32;
    this->aaBox = box;
}

// VERIFY: 0794718c auto
// OFFSET: 0x0079AE10
void CAaBspDigestCache::RemoveEntry(const CAaBspNode* node) {
    uint32_t bucket = ((reinterpret_cast<uintptr_t>(node) >> 5) ^ node->nFaces) & 0x7F;

    for (int32_t i = 0; i < 8; i++) {
        if (this->m_nodes[bucket * 8 + i] == node) {
            this->m_nodes[bucket * 8 + i] = nullptr;
            memset(&this->m_digests[bucket * 8 + i], 0, sizeof(this->m_digests[bucket * 8 + i]));
        }
    }
}

// VERIFY: b71147d6 manual
// OFFSET: 0x0079AE80
void CAaBspDigestCache::GenerateDigest(CAaBspNodeDigest* digest, const CAaBsp& bsp, const CAaBspNode* node, const BuildingGroup& group) {
    uint16_t slots[1024];
    uint32_t hash[1024];

    memset(digest, 0, sizeof(*digest));
    digest->m_node = node;
    digest->m_status = CAaBspNodeDigest::STATUS_OK;
    digest->m_nVertices = 0;
    digest->m_nFaces = 0;
    memset(hash, 0xFF, sizeof(hash));

    if (node->nFaces > sizeof(digest->m_faceIndices) / sizeof(digest->m_faceIndices[0])) {
        digest->m_status = CAaBspNodeDigest::STATUS_TOO_MANY_FACES;
        return;
    }


    for (int32_t i = 0; i < node->nFaces; i++) {
        uint32_t face = bsp.NodeFace(node->faceStart + i);
        digest->m_faceIndices[i] = face;

        for (int32_t j = 0; j < 3; j++) {
            uint32_t idxVal = group.faces.Corner(face * 3 + j);
            int32_t index = idxVal & 0x3FF;
            int32_t found = -1;

            do {
                if (hash[index] == idxVal) {
                    found = index;
                } else if (hash[index] == 0xFFFFFFFF) {
                    if (digest->m_nVertices >= sizeof(digest->m_vertices) / sizeof(digest->m_vertices[0])) {
                        digest->m_status = CAaBspNodeDigest::STATUS_TOO_MANY_VERTICES;
                        return;
                    }

                    digest->m_vertices[digest->m_nVertices] = group.positions[idxVal];
                    digest->m_vertexIndices[digest->m_nVertices] = idxVal;
                    slots[index] = digest->m_nVertices;
                    hash[index] = idxVal;
                    digest->m_nVertices++;
                    found = index;
                } else {
                    index = (index + 1) & 0x3FF;
                }
            } while (found < 0);

            digest->m_faceVertexIndices[digest->m_nFaces * 3 + j] = slots[found];
        }

        digest->m_faceFlags[digest->m_nFaces] = group.faces.flags[face] & ~BuildingFace::F_COLLIDE_HIT;
        digest->m_nFaces++;
    }
}

// VERIFY: f0141529 auto
// OFFSET: 0x0079B070
CAaBsp::CAaBsp() {
    this->unused_0064 = 0;
    this->rootNode = nullptr;
    this->nodes = nullptr;
    this->nodeFaceIndices = nullptr;
    this->nodeFaceIndices32 = nullptr;
    this->nNodes = 0;
    this->nNodeFaceIndices = 0;
    this->faceVertexIndices = nullptr;
    this->nFaceVertexIndices = 0;
    this->vertices = nullptr;
    this->nVertices = 0;
    this->nodeSize = 0;
    this->nodeNext = 0;
    this->nodeFaceIndicesSize = 0;
    this->nodeFaceIndicesNext = 0;
    this->buildFaceIndices = nullptr;
    this->buildFaceIndicesNext = 0;
    this->buildFaceIndicesSize = 0;
    this->treeDepth = 0;
    this->bFree = 1;
    this->avgNodeFaces = 0;
}

// VERIFY: d4f35ea3 manual
// OFFSET: 0x0079B0D0
void CAaBsp::Free() {
    if (g_BspDigestCache) {
        for (uint32_t i = 0; i < this->nNodes; i++) {
            if (this->nodes[i].flags & CAaBspNode::Flag_Leaf) {
                g_BspDigestCache->RemoveEntry(&this->nodes[i]);
            }
        }
    }

    if (this->bFree) {
        if (this->nodes) {
            SMemFree(const_cast<CAaBspNode*>(this->nodes), __FILE__, __LINE__, 0);
        }

        if (this->nodeFaceIndices) {
            SMemFree(const_cast<uint16_t*>(this->nodeFaceIndices), __FILE__, __LINE__, 0);
        }
    }

    if (this->buildFaceIndices) {
        SMemFree(this->buildFaceIndices, __FILE__, __LINE__, 0);
    }
}

// VERIFY: 9ace68d7 manual
// OFFSET: 0x0079B160
CAaBspDigestCache::CAaBspDigestCache() {
    memset(this->m_nodes, 0, sizeof(this->m_nodes));
    memset(this->m_digests, 0, sizeof(this->m_digests));
}

// VERIFY: e8af2097 manual
// OFFSET: 0x0079B1C0
void CAaBspDigestCache::Reset() {
    memset(this->m_nodes, 0, sizeof(this->m_nodes));
    memset(this->m_digests, 0, sizeof(this->m_digests));
}

// VERIFY: e236ae07 manual
// OFFSET: 0x0079B1F0
CAaBspNodeDigest* CAaBspDigestCache::GetDigest(const CAaBsp& bsp, const CAaBspNode* node, const BuildingGroup& group) {
    uint32_t bucket = ((reinterpret_cast<uintptr_t>(node) >> 5) ^ node->nFaces) & 0x7F;
    int32_t freecol = -1;
    int32_t foundSlot = -1;

    for (int32_t i = 0; i < 8; i++) {
        const CAaBspNode* entry = this->m_nodes[bucket * 8 + i];

        if (entry == node) {
            foundSlot = i;
            break;
        }

        // A slot emptied in the middle of a bucket does not end the search: the node may sit further on, and
        // a second entry for it would outlive the node.
        if (!entry && freecol < 0) {
            freecol = i;
        }
    }

    CAaBspNodeDigest* digest;

    if (foundSlot >= 0) {
        digest = &this->m_digests[bucket * 8 + foundSlot];
    } else {
        if (freecol < 0) {
            freecol = ++CAaBspDigestCache::s_digestReplaceIndex & 7;
        }

        STORM_ASSERT(freecol >= 0);

        this->m_nodes[bucket * 8 + freecol] = node;
        digest = &this->m_digests[bucket * 8 + freecol];
        this->GenerateDigest(digest, bsp, node, group);
    }

    return digest->m_status != CAaBspNodeDigest::STATUS_OK ? nullptr : digest;
}

// VERIFY: d2b6bd78 auto
// OFFSET: 0x0079B2B0
CAaBsp::~CAaBsp() {
    this->Free();
}

// VERIFY: cd56c434 auto
// OFFSET: 0x0079B2C0
void CAaBsp::Clear() {
    this->Free();
    this->rootNode = nullptr;
    this->nodes = nullptr;
    this->nodeFaceIndices = nullptr;
    this->nodeFaceIndices32 = nullptr;
    this->nNodes = 0;
    this->nNodeFaceIndices = 0;
    this->faceVertexIndices = nullptr;
    this->nFaceVertexIndices = 0;
    this->vertices = nullptr;
    this->nVertices = 0;
    this->nodeSize = 0;
    this->nodeNext = 0;
    this->nodeFaceIndicesSize = 0;
    this->nodeFaceIndicesNext = 0;
    this->buildFaceIndices = nullptr;
    this->buildFaceIndicesNext = 0;
    this->buildFaceIndicesSize = 0;
    this->treeDepth = 0;
    this->bFree = 1;
    this->avgNodeFaces = 0;
}
