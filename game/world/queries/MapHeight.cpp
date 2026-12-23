#include "game/world/map/CMap.h"
#include "game/world/map/MapDefs.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/base/Handle.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/cmath.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/map/MapLoad.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "engine/graphics/device/Gx.h"

// STATIC: 0x00AEDF58
static const uint32_t s_flightTriangles[8][3] = {
    { 3, 0, 4 },
    { 0, 1, 4 },
    { 1, 2, 4 },
    { 2, 5, 4 },
    { 5, 8, 4 },
    { 8, 7, 4 },
    { 7, 6, 4 },
    { 6, 3, 4 },
};

// STATIC: 0x00AEDFB8
static const float s_flightVertices[9][2] = {
    { 0.0f, 0.0f },
    { 0.0f, -266.66666f },
    { 0.0f, -MD_AREA_POLY_SIZE },
    { -266.66666f, 0.0f },
    { -266.66666f, -266.66666f },
    { -266.66666f, -MD_AREA_POLY_SIZE },
    { -MD_AREA_POLY_SIZE, 0.0f },
    { -MD_AREA_POLY_SIZE, -266.66666f },
    { -MD_AREA_POLY_SIZE, -MD_AREA_POLY_SIZE },
};

// VERIFY: de8ab0e3 manual
// OFFSET: 0x007AD3B0
bool CMap::GetHeightTerrain(CMapChunk* chunk, C3Vector& pos, int32_t cellX, int32_t cellY, float* outHeight) {
    int32_t col = cellX & MAP_CELL_INDEX_MASK;
    int32_t row = cellY & MAP_CELL_INDEX_MASK;

    if (chunk->header->holes & CMap::s_holeMask[4 * (row >> 1) + (col >> 1)]) {
        return false;
    }

    float originX = row * -SMOLTILE_SIZE;
    float originY = -SMOLTILE_SIZE * col;

    float dx = pos.x - chunk->topLeftCoords.x;
    float dy = pos.y - chunk->topLeftCoords.y;

    int32_t fan = 0;

    if (((originX + CMap::s_subchunkCoords[2].x) - (originX + CMap::s_subchunkCoords[0].x)) * ((originY + CMap::s_subchunkCoords[2].y) - dy) - ((originY + CMap::s_subchunkCoords[2].y) - (originY + CMap::s_subchunkCoords[0].y)) * ((originX + CMap::s_subchunkCoords[2].x) - dx) <= 0.0f) {
        fan = 1;
    }

    if (((originX + CMap::s_subchunkCoords[3].x) - (originX + CMap::s_subchunkCoords[1].x)) * ((originY + CMap::s_subchunkCoords[3].y) - dy) - ((originY + CMap::s_subchunkCoords[3].y) - (originY + CMap::s_subchunkCoords[1].y)) * ((originX + CMap::s_subchunkCoords[3].x) - dx) <= 0.0f) {
        fan += 2;
    }

    float* height = &chunk->height[TERRAIN_CHUNK_VERTEX_ROW_STRIDE * row + col];

    C3Vector a(originX + CMap::s_subchunkCoords[CMap::s_subchunkIndices[2 * fan]].x, originY + CMap::s_subchunkCoords[CMap::s_subchunkIndices[2 * fan]].y, height[CMap::s_fanIndices[2 * fan]]);
    C3Vector b(originX + CMap::s_subchunkCoords[CMap::s_subchunkIndices[2 * fan + 1]].x, originY + CMap::s_subchunkCoords[CMap::s_subchunkIndices[2 * fan + 1]].y, height[CMap::s_fanIndices[2 * fan + 1]]);
    C3Vector c(originX + CMap::s_subchunkCoords[4].x, originY + CMap::s_subchunkCoords[4].y, height[9]);

    if (CMap::s_useSSE) {
        float ax = a.x - c.x;
        float ay = a.y - c.y;
        float az = a.z - c.z;
        float bx = b.x - c.x;
        float by = b.y - c.y;
        float bz = b.z - c.z;

        float nx = bz * ay - az * by;
        float ny = az * bx - bz * ax;
        float nz = ax * by - ay * bx;

        float scale = 1.0f / CMath::sqrt_(ny * ny + nz * nz + 0.0f * 0.0f + nx * nx);

        *outHeight = chunk->topLeftCoords.z - (ny * scale * dy + nx * scale * dx - (c.z * (nz * scale) + c.y * (ny * scale) + c.x * (nx * scale))) / (nz * scale);

        return true;
    }

    C4Plane plane;
    plane.From3Pos(c, a, b);

    *outHeight = chunk->topLeftCoords.z - (plane.n.y * dy + plane.n.x * dx + plane.d) / plane.n.z;

    return true;
}

// VERIFY: b2919fa1 manual
// OFFSET: 0x007AD700
int32_t CMap::GetFlightBounds(const C3Vector& pos, float* height, int32_t which) {
    if (CMap::bDungeon) {
        return 0;
    }

    int32_t layer = which == 1 ? 9 : 0;
    float x = -(pos.x - HALF_WORLD_SIZE);
    float y = -(pos.y - HALF_WORLD_SIZE) * 0.00375f;
    int32_t cellY = CMath::fint_(y - 0.5f);
    x = x * 0.00375f;
    int32_t cellX = CMath::fint_(x - 0.5f);

    CMapArea* area = CMap::GetArea(cellY >> 1, cellX >> 1);

    if (!area || area->asyncObject || !area->flyingBbox) {
        return 0;
    }

    int16_t* bounds = area->flyingBbox;
    float dx = pos.x - area->topLeft2.x;
    float dy = pos.y - area->topLeft2.y;
    uint32_t triangle;

    if (cellY & 1) {
        if (cellX & 1) {
            triangle = dy < dx ? 4 : 5;
        } else {
            triangle = dy < -MD_AREA_POLY_SIZE - dx ? 3 : 2;
        }
    } else {
        if (cellX & 1) {
            triangle = dy < -MD_AREA_POLY_SIZE - dx ? 6 : 7;
        } else {
            triangle = dy < dx ? 1 : 0;
        }
    }

    uint32_t a = s_flightTriangles[triangle][0];
    uint32_t b = s_flightTriangles[triangle][1];
    uint32_t c = s_flightTriangles[triangle][2];

    float ax = s_flightVertices[a][0];
    float ay = s_flightVertices[a][1];
    float az = static_cast<float>(bounds[layer + a]);
    float bx = s_flightVertices[b][0];
    float by = s_flightVertices[b][1];
    float bz = static_cast<float>(bounds[layer + b]);
    float cx = s_flightVertices[c][0];
    float cy = s_flightVertices[c][1];
    float cz = static_cast<float>(bounds[layer + c]);

    float e1x = bx - ax;
    float e1y = by - ay;
    float e1z = bz - az;
    float e2x = cx - ax;
    float e2y = cy - ay;
    float e2z = cz - az;

    C3Vector normal(e1y * e2z - e1z * e2y, e1z * e2x - e2z * e1x, e1x * e2y - e1y * e2x);
    normal.Normalize();

    *height = (normal.y * dy - (ax * normal.x + ay * normal.y + az * normal.z) + normal.x * dx) * (-1.0f / normal.z);
    return 1;
}

// VERIFY: aa1eecbc auto
// OFFSET: 0x007AD940
void CMap::QueryDoodadDefHitTests(TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> >* list, const C3Vector& start, const C3Vector& end) {
    for (CMapBaseObjLink* link = list->Head(); link; link = list->Next(link)) {
        CMapDoodadDef* doodadDef = static_cast<CMapDoodadDef*>(link->owner);

        if (doodadDef->queryTag == CMap::s_queryTag || doodadDef->collisionGuid) {
            continue;
        }

        if ((doodadDef->flags & MAPOBJ_FLAG_NO_HITTEST) || !(doodadDef->flags & MAPOBJ_FLAG_PREPARED)) {
            continue;
        }

        CM2Model* model = doodadDef->model;

        if (!model) {
            continue;
        }

        if (start.x > doodadDef->bbox.t.x || start.x < doodadDef->bbox.b.x || start.y > doodadDef->bbox.t.y || start.y < doodadDef->bbox.b.y || end.z > doodadDef->bbox.t.z || start.z < doodadDef->bbox.b.z) {
            continue;
        }

        model->AddToHitList(CM2Model::HIT_TEST_COLLISION, 0, doodadDef);

        doodadDef->queryTag = CMap::s_queryTag;
    }
}

// VERIFY: 50db1a05 manual
// OFFSET: 0x007ADA80
void CMap::VectorIntersectMapObjs(CMapChunk* chunk, const C3Vector& start, const C3Vector& end, float* t) {
    float invHeight = 1.0f / (start.z - end.z);

    if (chunk) {
        float hitT = 1.0f;

        for (CMapBaseObjLink* link = chunk->mapObjDefLinkList.Head(); link; link = chunk->mapObjDefLinkList.Next(link)) {
            CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(link->owner);

            if (mapObjDef->flags & (MAPOBJ_FLAG_NO_HITTEST | MAPOBJ_FLAG_NO_DEPTH_SORT)) {
                continue;
            }

            CMapObj* mapObj = mapObjDef->mapObj;

            if (!mapObj) {
                continue;
            }

            C3Vector localStart = start * mapObjDef->invMat;
            C3Vector localEnd = end * mapObjDef->invMat;

            if (mapObj->TestBounds(localStart, localEnd)) {
                float normalDot = 0.0f;

                if (mapObj->VectorIntersect(localStart, localEnd, WORLD_QUERY_RENDER_MASK | WORLD_QUERY_LIQUID, 0, &hitT, nullptr, mapObjDef, &normalDot, nullptr) && hitT < *t) {
                    *t = hitT;

                    if (normalDot >= 0.0f) {
                        *t = hitT - ((1.0f - normalDot * invHeight) * invHeight + invHeight);

                        if (*t < 0.0f) {
                            *t = 0.0f;
                        }
                    }
                }
            }

            for (CMapBaseObjLink* groupLink = mapObjDef->groupLinkList.Head(); groupLink; groupLink = mapObjDef->groupLinkList.Next(groupLink)) {
                CMapObjDefGroup* group = static_cast<CMapObjDefGroup*>(groupLink->owner);

                if (start.x <= group->aaBox.t.x && start.x >= group->aaBox.b.x && start.y <= group->aaBox.t.y && start.y >= group->aaBox.b.y && end.z <= group->aaBox.t.z && start.z >= group->aaBox.b.z) {
                    CMap::QueryDoodadDefHitTests(&group->doodadDefLinkList, start, end);
                }
            }
        }

        return;
    }

    float hitT = 1.0f;

    for (CMapBaseObjLink* link = CMap::mapObjDefLinkList.Head(); link; link = CMap::mapObjDefLinkList.Next(link)) {
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(link->owner);

        if (mapObjDef->flags & MAPOBJ_FLAG_NO_HITTEST) {
            continue;
        }

        CMapObj* mapObj = mapObjDef->mapObj;

        if (!mapObj) {
            continue;
        }

        C3Vector localStart = start * mapObjDef->invMat;
        C3Vector localEnd = end * mapObjDef->invMat;

        if (mapObj->TestBounds(localStart, localEnd)) {
            float normalDot = 0.0f;

            if (mapObj->VectorIntersect(const_cast<C3Vector&>(start), const_cast<C3Vector&>(end), WORLD_QUERY_RENDER_MASK | WORLD_QUERY_LIQUID, 0, &hitT, nullptr, mapObjDef, &normalDot, nullptr) && hitT < *t) {
                *t = hitT;

                if (normalDot >= 0.0f) {
                    *t = hitT - ((1.0f - normalDot * invHeight) * invHeight + invHeight);

                    if (*t < 0.0f) {
                        *t = 0.0f;
                    }
                }
            }
        }

        for (CMapBaseObjLink* groupLink = mapObjDef->groupLinkList.Head(); groupLink; groupLink = mapObjDef->groupLinkList.Next(groupLink)) {
            CMapObjDefGroup* group = static_cast<CMapObjDefGroup*>(groupLink->owner);

            if (start.x <= group->aaBox.t.x && start.x >= group->aaBox.b.x && start.y <= group->aaBox.t.y && start.y >= group->aaBox.b.y && end.z <= group->aaBox.t.z && start.z >= group->aaBox.b.z) {
                CMap::QueryDoodadDefHitTests(&group->doodadDefLinkList, start, end);
            }
        }
    }
}

// VERIFY: c6ec57f9 manual
// OFFSET: 0x007ADE10
bool CMap::QueryHeight(const C3Vector& position, float range, float* height) {
    if (range < 0.01f) {
        return false;
    }

    CMap::s_queryTag++;
    float bestHeight = -100000.0f;
    bool found = false;
    CMapChunk* chunk = nullptr;

    if (!CMap::bDungeon) {
        float chunkY = -(position.y - HALF_WORLD_SIZE) * OO_COORD_TO_SUBCHUNK;
        float chunkX = OO_COORD_TO_SUBCHUNK * -(position.x - HALF_WORLD_SIZE);
        int32_t cellY = CMath::fint_(chunkY - 0.5f);
        int32_t cellX = CMath::fint_(chunkX - 0.5f);
        CMapArea* area = CMap::GetAreaForCell(cellY, cellX);

        if (!area || area->asyncObject) {
            return false;
        }

        chunk = area->GetChunkForCell(cellY, cellX);

        if (chunk) {
            float liquidHeight = 0.0f;
            C2Vector chunkPos(chunkY, chunkX);
            C3Vector pos = position;
            found = CMap::GetHeightTerrain(chunk, pos, cellY, cellX, &bestHeight);

            if (chunk->GetLiquidHeight(chunkPos, &liquidHeight) && liquidHeight > bestHeight) {
                bestHeight = liquidHeight;
            }
        }
    }

    C3Vector top(position.x, position.y, position.z + range);
    C3Vector bottom(position.x, position.y, position.z - range);
    World::s_m2Scene->BeginHitTest();
    float t = 1.0f;
    CMap::VectorIntersectMapObjs(chunk, top, bottom, &t);

    if (chunk) {
        CMap::QueryDoodadDefHitTests(&chunk->doodadDefLinkList, top, bottom);
    }

    World::s_m2Scene->EndHitTestCollisionWorld(top, bottom, t);

    if (t >= 1.0f) {
        if (found) {
            *height = bestHeight;
            return true;
        }

        return false;
    }

    *height = top.z - t * (range + range);

    if (bestHeight > *height) {
        *height = bestHeight;
    }

    return true;
}
