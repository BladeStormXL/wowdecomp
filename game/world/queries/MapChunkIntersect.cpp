#include "game/world/terrain/CMapChunk.h"
#include "engine/math/Color.h"
#include "game/world/map/MapDefs.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/doodads/CDetailDoodadData.h"
#include "engine/math/crandom.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/NTempest.h"
#include <cfloat>
#include <cmath>
#include "engine/memory/CDataAllocator.h"
#include "engine/base/RCString.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/Types.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2iVector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CiRect.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/sound/SoundInterface2.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/DayNight.h"
#include "engine/models/M2Light.h"

// STATIC: 0x00A405E8
static const int32_t s_subVertexTriangles[12] = { 17, 9, 0, 9, 1, 0, 9, 17, 18, 9, 18, 1 };

// STATIC: 0x00A40618
static const int32_t s_subVertexIndexFlat[5] = { 0, 9, 17, 1, 18 };


// VERIFY: 774ebb1a manual
// OFFSET: 0x007D8730
int32_t CMapChunk::Intersect(int32_t subX, int32_t subY, const C3Ray& ray, float* t) {
    BOOL hit = 0;

    if (this->header->holes & CMap::s_holeMask[4 * (subY >> 1) + (subX >> 1)]) {
        return 0;
    }

    int32_t base = TERRAIN_CHUNK_VERTEX_ROW_STRIDE * subY + subX;

    for (uint32_t i = 0; i < 4; i++) {
        uint32_t tri[3] = { static_cast<uint32_t>(base + 9), static_cast<uint32_t>(base + CMap::s_fanIndices[2 * i + 1]), static_cast<uint32_t>(base + CMap::s_fanIndices[2 * i]) };
        CMapChunk::vertexList[tri[0]].z = this->height[tri[0]];
        CMapChunk::vertexList[tri[1]].z = this->height[tri[1]];
        CMapChunk::vertexList[tri[2]].z = this->height[tri[2]];
        float hitT = 0.0f;

        if (NTempest::Intersect(ray, CMapChunk::vertexList, tri, &hitT, nullptr, 0.01f)) {
            hit = 1;

            if (hitT < *t && hitT >= 0.0f) {
                *t = hitT;
            }
        }
    }

    return hit;
}

// VERIFY: ba2b9143 manual
// OFFSET: 0x007D8840
void CMapChunk::Intersect(CiRect* rect, CAaBox* box, TSGrowableArray<CFacet>* facets) {
    STORM_ASSERT(s_subVertexIndexFlat[4] == 18); // 12213: "CMap::m_subVertexIndex[2][2] == 18"

    int32_t base = TERRAIN_CHUNK_VERTEX_ROW_STRIDE * rect->minY + rect->minX;
    float* height = &this->height[base];
    C3Vector* vertices = &CMapChunk::vertexList[base];
    int32_t rowSkip = TERRAIN_CHUNK_VERTEX_ROW_STRIDE - (rect->maxX - rect->minX + 1);

    for (int32_t y = rect->minY; y <= rect->maxY; y++) {
        for (int32_t x = rect->minX; x <= rect->maxX; x++, height++, vertices++) {
            if (this->header->holes & CMap::s_holeMask[4 * (y >> 1) + (x >> 1)]) {
                continue;
            }

            uint8_t outcodes[20];

            for (uint32_t i = 0; i < sizeof(s_subVertexIndexFlat) / sizeof(s_subVertexIndexFlat[0]); i++) {
                int32_t index = s_subVertexIndexFlat[i];
                vertices[index].z = height[index];
                outcodes[index] = static_cast<uint8_t>(CWorldMath::ComputeAaBoxOutcode(box, &vertices[index]));
            }

            for (uint32_t tri = 0; tri < sizeof(s_subVertexTriangles) / sizeof(s_subVertexTriangles[0]); tri += 3) {
                const int32_t* indices = &s_subVertexTriangles[tri];

                if (outcodes[indices[0]] & outcodes[indices[1]] & outcodes[indices[2]]) {
                    if (!(CWorld::enables & Enables::Enable_CollisionDebug)) {
                        continue;
                    }

                    CFacet facet(0.0f);
                    facet.vertices[0] = this->topLeftCoords + vertices[indices[0]];
                    facet.vertices[1] = this->topLeftCoords + vertices[indices[1]];
                    facet.vertices[2] = this->topLeftCoords + vertices[indices[2]];
                    facet.plane.From3Pos(facet.vertices[0], facet.vertices[1], facet.vertices[2]);
                    CImVector color;
                    *reinterpret_cast<uint32_t*>(&color) = 0x80FF0000;
                    CMap::TestQueryAdd(facet, color, nullptr);
                    continue;
                }

                CFacet* facet = facets->New();
                facet->vertices[0] = vertices[indices[0]] + this->topLeftCoords;
                facet->vertices[1] = vertices[indices[1]] + this->topLeftCoords;
                facet->vertices[2] = vertices[indices[2]] + this->topLeftCoords;

#if defined(WOWDECOMP_ASSERTIONS)
                // Assertion builds only (12213 MapChunkIntersect.cpp:180-182).
                for (uint32_t v = 0; v < 3; v++) {
                    const C3Vector& vertex = facet->vertices[v];

                    if (!CMath::finite_(vertex.x) || !CMath::finite_(vertex.y) || !CMath::finite_(vertex.z)) {
                        SErrPrepareAppFatal(__FILE__, __LINE__);
                        SErrDisplayAppFatal("CMapChunk::Intersect: bad vertex (%f,%f,%f)", vertex.x, vertex.y, vertex.z);
                    }
                }
#endif

                if (CMap::s_useSSE) {
                    C3Vector e1 = facet->vertices[1] - facet->vertices[0];
                    C3Vector e2 = facet->vertices[2] - facet->vertices[0];
                    facet->plane.n.x = e1.y * e2.z - e1.z * e2.y;
                    facet->plane.n.y = e1.z * e2.x - e2.z * e1.x;
                    facet->plane.n.z = e2.y * e1.x - e2.x * e1.y;
                    float scale = 1.0f / CMath::sqrt_(facet->plane.n.SquaredMag());
                    facet->plane.n.x *= scale;
                    facet->plane.n.y *= scale;
                    facet->plane.n.z *= scale;
                    facet->plane.d = -(facet->plane.n.z * facet->vertices[0].z + facet->plane.n.y * facet->vertices[0].y + facet->plane.n.x * facet->vertices[0].x);
                } else {
                    facet->plane.From3Pos(facet->vertices[0], facet->vertices[1], facet->vertices[2]);
                }

#if defined(WOWDECOMP_ASSERTIONS)
                // Assertion builds only (12213 MapChunkIntersect.cpp:194).
                if (!CMath::finite_(facet->plane.n.x) || !CMath::finite_(facet->plane.d)) {
                    SErrPrepareAppFatal(__FILE__, __LINE__);
                    SErrDisplayAppFatal("CMapChunk::Intersect: bad plane eq (%f,%f,%f,%f)", facet->plane.n.x, facet->plane.n.y, facet->plane.n.z, facet->plane.d);
                }
#endif

                if (CWorld::enables & Enables::Enable_CollisionDebug) {
                    CImVector color;
                    *reinterpret_cast<uint32_t*>(&color) = 0x8000FF00;
                    CMap::TestQueryAdd(*facet, color, nullptr);
                }
            }
        }

        height += rowSkip;
        vertices += rowSkip;
    }
}

// VERIFY: 2452b304 manual
// OFFSET: 0x007D8E00
void CMapChunk::Intersect(CiRect* rect, const CFrustum* frustum, TSGrowableArray<CFacet>* facets) {
    STORM_ASSERT(s_subVertexIndexFlat[4] == 18); // 12213: "CMap::m_subVertexIndex[2][2] == 18"

    int32_t base = TERRAIN_CHUNK_VERTEX_ROW_STRIDE * rect->minY + rect->minX;
    C3Vector* vertices = &CMapChunk::vertexList[base];
    float* height = &this->height[base];
    int32_t rowSkip = TERRAIN_CHUNK_VERTEX_ROW_STRIDE - (rect->maxX - rect->minX + 1);

    for (int32_t y = rect->minY; y <= rect->maxY; y++) {
        for (int32_t x = rect->minX; x <= rect->maxX; x++, vertices++, height++) {
            if (this->header->holes & CMap::s_holeMask[4 * (y >> 1) + (x >> 1)]) {
                continue;
            }

            uint8_t outcodes[20];

            for (uint32_t i = 0; i < sizeof(s_subVertexIndexFlat) / sizeof(s_subVertexIndexFlat[0]); i++) {
                int32_t index = s_subVertexIndexFlat[i];
                vertices[index].z = height[index];
                frustum->Cull(vertices[index], outcodes[index]);
            }

            for (uint32_t tri = 0; tri < sizeof(s_subVertexTriangles) / sizeof(s_subVertexTriangles[0]); tri += 3) {
                const int32_t* indices = &s_subVertexTriangles[tri];

                if (outcodes[indices[0]] & outcodes[indices[1]] & outcodes[indices[2]]) {
                    continue;
                }

                CFacet* facet = facets->New();
                facet->vertices[0] = vertices[indices[0]] + this->topLeftCoords;
                facet->vertices[1] = vertices[indices[1]] + this->topLeftCoords;
                facet->vertices[2] = vertices[indices[2]] + this->topLeftCoords;

                if (CMap::s_useSSE) {
                    C3Vector e1 = facet->vertices[1] - facet->vertices[0];
                    C3Vector e2 = facet->vertices[2] - facet->vertices[0];
                    facet->plane.n.x = e1.y * e2.z - e1.z * e2.y;
                    facet->plane.n.y = e1.z * e2.x - e2.z * e1.x;
                    facet->plane.n.z = e2.y * e1.x - e2.x * e1.y;
                    float scale = 1.0f / CMath::sqrt_(facet->plane.n.SquaredMag());
                    facet->plane.n.x *= scale;
                    facet->plane.n.y *= scale;
                    facet->plane.n.z *= scale;
                    facet->plane.d = -(facet->plane.n.z * facet->vertices[0].z + facet->plane.n.y * facet->vertices[0].y + facet->plane.n.x * facet->vertices[0].x);
                } else {
                    facet->plane.From3Pos(facet->vertices[0], facet->vertices[1], facet->vertices[2]);
                }
            }
        }

        vertices += rowSkip;
        height += rowSkip;
    }
}
