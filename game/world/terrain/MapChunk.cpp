#include "game/world/terrain/CMapChunk.h"
#include "engine/math/Color.h"
#include "game/world/map/MapDefs.h"
#include "game/world/liquid/KnownLiquidType.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/doodads/CDetailDoodadData.h"
#include "game/world/doodads/PlacedObjects.h"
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
#include "game/data/dbc/DBClient.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/liquid/Liquid.h"
#include "game/sound/SoundInterface2.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/liquid/WaterDraw.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/terrain/TerrainChunkNotices.h"
#include "game/world/terrain/TerrainChunkNumbers.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/DayNight.h"
#include "engine/models/M2Light.h"

float CMapChunk::s_geoToTex;

C3Vector CMapChunk::vertexList[TERRAIN_CHUNK_VERTEX_COUNT];

const int32_t CMapChunk::cornerVertexIndex[4] = { 0, 8, 136, 144 };

int32_t CMapChunk::farCornerIndex;

int32_t CMapChunk::nearCornerIndex;

/**
 * The colour of a vertex in the order of bytes the device takes; grey for a chunk without colours.
 *
 * @param shading    where the walk over the chunk's colours is; the chunk's own list tells whether it has any
 */
static inline CImVector VertexColor(const CImVector* chunkColors, const CImVector* shading, bool redFirst) {
    if (!chunkColors) {
        return CImVector(0x7F, 0x7F, 0x7F, 0xFF);
    }

    const CImVector color = *shading;
    return redFirst ? CImVector(color.r, color.g, color.b, color.a) : color;
}

void CMapChunk::GetVertexPosition(int32_t index, C3Vector* pos) {
    pos->x = CMapChunk::vertexList[index].x + this->topLeftCoords.x;
    pos->y = CMapChunk::vertexList[index].y + this->topLeftCoords.y;
    pos->z = this->height[index] + this->topLeftCoords.z;
}

void CMapChunk::SelectLights(CM2Lighting* lighting) {
    lighting->AddLight(&CMap::s_mapLight->light);

    if (CWorld::farFog > this->distToCamera && (this->flags & MAPOBJ_FLAG_UNPLACED)) {
        STORM_ASSERT(lightLinkList.Head() == nullptr);
        this->flags = static_cast<MapObjFlag>(this->flags & ~MAPOBJ_FLAG_UNPLACED);
    }

    DayNight::DNInfo* info = DayNight::GetInfo();
    C3Vector fogColor(info->fog.color);

    lighting->SetFog(fogColor, info->fog.start, info->fog.end, info->fog.density);
}

void CMapChunk::InitializeVertexGrid() {
    C3Vector* vertex = CMapChunk::vertexList;

    for (int32_t row = 0; row < TERRAIN_VERTICES_PER_CHUNK_AXIS; row++) {
        float x = row * -SMOLTILE_SIZE;

        for (int32_t col = 0; col < TERRAIN_VERTICES_PER_CHUNK_AXIS; col++) {
            vertex->x = x;
            vertex->y = 0.0f - col * SMOLTILE_SIZE;
            vertex++;
        }

        if (row < TERRAIN_TILES_PER_CHUNK_AXIS) {
            for (int32_t col = 0; col < TERRAIN_TILES_PER_CHUNK_AXIS; col++) {
                vertex->x = x - HALF_SMOLTILE_SIZE;
                vertex->y = 0.0f - col * SMOLTILE_SIZE - HALF_SMOLTILE_SIZE;
                vertex++;
            }
        }
    }
}

void CMapChunk::Initialize() {
    CMapRenderChunk::Initialize();
    CMapChunk::InitializeVertexGrid();
    CMapChunk::s_geoToTex = -1.0f / CMapChunk::vertexList[1].y;
}

void CMapChunk::Destroy() {
    CMapRenderChunk::Destroy();
}

void CMapChunk::AllocRenderChunkAndBatch() {
    this->m_renderChunk = CMap::AllocRenderChunk();
    STORM_ASSERT(m_renderChunk);
    this->m_renderChunk->AddBatch(this, nullptr, &this->topLeftCoords, CMapRenderChunk::BATCH_FLAGS::BATCH_NONE);
}

int16_t CMapChunk::CreateIndices(char* buf, int32_t baseVertex) {
    uint16_t* indexDst = reinterpret_cast<uint16_t*>(buf);
    int16_t totalIndices = 0;

    for (int row = 0; row < TERRAIN_TILES_PER_CHUNK_AXIS; ++row) {
        for (int col = 0; col < TERRAIN_TILES_PER_CHUNK_AXIS; ++col) {
            if (this->IsHole(col, row))
                continue;

            uint16_t TL = baseVertex + col;
            uint16_t TR = baseVertex + col + 1;
            uint16_t C = baseVertex + col + TERRAIN_VERTICES_PER_CHUNK_AXIS;
            uint16_t BL = baseVertex + col + TERRAIN_CHUNK_VERTEX_ROW_STRIDE;
            uint16_t BR = baseVertex + col + TERRAIN_CHUNK_VERTEX_ROW_STRIDE + 1;

            indexDst[0] = C;
            indexDst[1] = TL;
            indexDst[2] = BL;
            indexDst[3] = C;
            indexDst[4] = TR;
            indexDst[5] = TL;
            indexDst[6] = C;
            indexDst[7] = BR;
            indexDst[8] = TR;
            indexDst[9] = C;
            indexDst[10] = BL;
            indexDst[11] = BR;
            indexDst += 12;
            totalIndices += 12;
        }

        baseVertex += TERRAIN_CHUNK_VERTEX_ROW_STRIDE;
    }

    return totalIndices;
}

void __fastcall CWorldScene::AddMapChunk(CMapChunk* mapChunk) {
    if (CWorldScene::FrustumCull(&mapChunk->bbox)) {
        return;
    }

    C3Vector nearest(0.0f, 0.0f, 0.0f);
    CWorldScene::GetNearestCornerToCamera(&mapChunk->bbox, &nearest);
    const float* height = mapChunk->height;
    mapChunk->distToCamera = CWorldScene::camPlane.n.z * nearest.z + CWorldScene::camPlane.n.y * nearest.y + CWorldScene::camPlane.n.x * nearest.x + CWorldScene::camPlane.d;

    int32_t index = CMapChunk::cornerVertexIndex[CMapChunk::farCornerIndex];
    C3Vector corner;
    corner.z = 0.0f;
    corner.x = CMapChunk::vertexList[index].x + mapChunk->topLeftCoords.x;
    corner.y = CMapChunk::vertexList[index].y + mapChunk->topLeftCoords.y;
    corner.z = height[index] + mapChunk->topLeftCoords.z;
    CWorldScene::AddMapChunkToRenderList(mapChunk, &corner);
}

void CMapChunk::CreateVerticesWorld(CGxVertexPN* v, const C3Vector& offset) {
    static float cols[TERRAIN_VERTICES_PER_CHUNK_AXIS];
    static float rows[TERRAIN_VERTICES_PER_CHUNK_AXIS];

    float left = 17066.666f - this->cOffset.x * 33.333332f;
    float top = 17066.666f - this->cOffset.y * 33.333332f;
    rows[0] = top;
    cols[0] = left;
    rows[1] = top - SMOLTILE_SIZE;
    rows[2] = top - 8.333333f;
    rows[3] = top - 12.5f;
    rows[4] = top - 16.666666f;
    rows[5] = top - 20.833332f;
    rows[6] = top - 25.0f;
    rows[7] = top - 29.166666f;
    cols[1] = left - SMOLTILE_SIZE;
    cols[2] = left - 8.333333f;
    cols[3] = left - 12.5f;
    cols[4] = left - 16.666666f;
    cols[5] = left - 20.833332f;
    cols[6] = left - 25.0f;
    cols[7] = left - 29.166666f;
    rows[8] = 17066.666f - 33.333332f * (this->cOffset.y + 1);
    cols[8] = 17066.666f - (this->cOffset.x + 1) * 33.333332f;

    const float* height = this->height;
    const int8_t* normals = this->normals;

    for (int32_t row = 0; row < TERRAIN_VERTICES_PER_CHUNK_AXIS; row++) {
        for (int32_t col = 0; col < TERRAIN_VERTICES_PER_CHUNK_AXIS; col++) {
            v->p.x = rows[row];
            v->p.y = cols[col];
            v->p.z = this->topLeftCoords.z + height[col];
            v->n.x = normals[3 * col + 0] * 0.0078740157f;
            v->n.y = normals[3 * col + 1] * 0.0078740157f;
            v->n.z = normals[3 * col + 2] * 0.0078740157f;
            v++;
        }

        height += TERRAIN_VERTICES_PER_CHUNK_AXIS;
        normals += 3 * TERRAIN_VERTICES_PER_CHUNK_AXIS;

        if (row < TERRAIN_TILES_PER_CHUNK_AXIS) {
            for (int32_t col = 0; col < TERRAIN_TILES_PER_CHUNK_AXIS; col++) {
                v->p.x = rows[row] - HALF_SMOLTILE_SIZE;
                v->p.y = cols[col] - HALF_SMOLTILE_SIZE;
                v->p.z = this->topLeftCoords.z + height[col];
                v->n.x = normals[3 * col + 0] * 0.0078740157f;
                v->n.y = normals[3 * col + 1] * 0.0078740157f;
                v->n.z = normals[3 * col + 2] * 0.0078740157f;
                v++;
            }

            height += TERRAIN_TILES_PER_CHUNK_AXIS;
            normals += 3 * TERRAIN_TILES_PER_CHUNK_AXIS;
        }
    }
}

void CMapChunk::CreateVerticesWorld(CGxVertexPNC* v, const C3Vector& offset) {
    static float cols[TERRAIN_VERTICES_PER_CHUNK_AXIS];
    static float rows[TERRAIN_VERTICES_PER_CHUNK_AXIS];

    float left = 17066.666f - this->cOffset.x * 33.333332f;
    float top = 17066.666f - this->cOffset.y * 33.333332f;
    rows[0] = top;
    cols[0] = left;
    rows[1] = top - SMOLTILE_SIZE;
    rows[2] = top - 8.333333f;
    rows[3] = top - 12.5f;
    rows[4] = top - 16.666666f;
    rows[5] = top - 20.833332f;
    rows[6] = top - 25.0f;
    rows[7] = top - 29.166666f;
    cols[1] = left - SMOLTILE_SIZE;
    cols[2] = left - 8.333333f;
    cols[3] = left - 12.5f;
    cols[4] = left - 16.666666f;
    cols[5] = left - 20.833332f;
    cols[6] = left - 25.0f;
    cols[7] = left - 29.166666f;
    rows[8] = 17066.666f - 33.333332f * (this->cOffset.y + 1);
    cols[8] = 17066.666f - (this->cOffset.x + 1) * 33.333332f;

    const int8_t* normals = this->normals;
    const CImVector* shading = this->vertexShading;
    const float* height = this->height;
    const bool redFirst = g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba;

    for (int32_t row = 0; row < TERRAIN_VERTICES_PER_CHUNK_AXIS; row++) {
        for (int32_t col = 0; col < TERRAIN_VERTICES_PER_CHUNK_AXIS; col++) {
            v->m_position.x = rows[row];
            v->m_position.y = cols[col];
            v->m_position.z = this->topLeftCoords.z + *height;
            v->m_normal.x = normals[0] * 0.0078740157f;
            v->m_normal.y = normals[1] * 0.0078740157f;
            v->m_normal.z = normals[2] * 0.0078740157f;

            v->m_color = VertexColor(this->vertexShading, shading, redFirst);
            height++;
            v++;
            normals += 3;
            shading++;
        }

        if (row < TERRAIN_TILES_PER_CHUNK_AXIS) {
            for (int32_t col = 0; col < TERRAIN_TILES_PER_CHUNK_AXIS; col++) {
                v->m_position.x = rows[row] - HALF_SMOLTILE_SIZE;
                v->m_position.y = cols[col] - HALF_SMOLTILE_SIZE;
                v->m_position.z = this->topLeftCoords.z + *height;
                v->m_normal.x = normals[0] * 0.0078740157f;
                v->m_normal.y = normals[1] * 0.0078740157f;
                v->m_normal.z = normals[2] * 0.0078740157f;

                v->m_color = VertexColor(this->vertexShading, shading, redFirst);
                height++;
                v++;
                normals += 3;
                shading++;
            }
        }
    }
}

void CMapChunk::CreateVerticesLocal(CGxVertexPN* v) {
    const float stepX = (17066.666f - (float)this->cOffset.x * 33.333332f - (17066.666f - (float)(this->cOffset.x + 1) * 33.333332f)) * -0.125f;
    const float stepY = (17066.666f - (float)this->cOffset.y * 33.333332f - (17066.666f - (float)(this->cOffset.y + 1) * 33.333332f)) * -0.125f;

    const float halfStepX = stepX * 0.5f;

    const float* height = this->height;
    const int8_t* normals = this->normals;

    for (int row = 0; row < TERRAIN_VERTICES_PER_CHUNK_AXIS; row++) {
        const float outerX = (float)row * stepY;

        for (int col = 0; col < TERRAIN_VERTICES_PER_CHUNK_AXIS; col++) {
            v->p.x = outerX;
            v->p.y = (float)col * stepX;
            v->p.z = height[col];
            v->n.x = normals[col * 3 + 0] * 0.0078740157f;
            v->n.y = normals[col * 3 + 1] * 0.0078740157f;
            v->n.z = normals[col * 3 + 2] * 0.0078740157f;
            v++;
        }

        height += TERRAIN_VERTICES_PER_CHUNK_AXIS;
        normals += 3 * TERRAIN_VERTICES_PER_CHUNK_AXIS;

        if (row < TERRAIN_TILES_PER_CHUNK_AXIS) {
            const float innerX = (float)row * stepX + 0.5f * stepY;

            for (int col = 0; col < TERRAIN_TILES_PER_CHUNK_AXIS; col++) {
                v->p.x = innerX;
                v->p.y = (float)col * stepY + halfStepX;
                v->p.z = height[col];
                v->n.x = normals[col * 3 + 0] * 0.0078740157f;
                v->n.y = normals[col * 3 + 1] * 0.0078740157f;
                v->n.z = normals[col * 3 + 2] * 0.0078740157f;
                v++;
            }

            height += TERRAIN_TILES_PER_CHUNK_AXIS;
            normals += 3 * TERRAIN_TILES_PER_CHUNK_AXIS;
        }
    }
}

void CMapChunk::CreateVerticesLocal(CGxVertexPNC* v) {
    float stepX = (17066.666f - this->cOffset.x * 33.333332f - (17066.666f - (this->cOffset.x + 1) * 33.333332f)) * -0.125f;
    float stepY = -0.125f * (17066.666f - this->cOffset.y * 33.333332f - (17066.666f - 33.333332f * (this->cOffset.y + 1)));
    float halfStepX = stepX * 0.5f;
    float halfStepY = 0.5f * stepY;

    const float* height = this->height;
    const int8_t* normals = this->normals;
    const CImVector* shading = this->vertexShading;
    const bool redFirst = g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba;

    for (int32_t row = 0; row < TERRAIN_VERTICES_PER_CHUNK_AXIS; row++) {
        for (int32_t col = 0; col < TERRAIN_VERTICES_PER_CHUNK_AXIS; col++) {
            v->m_position.x = stepY * row;
            v->m_position.y = col * stepX;
            v->m_position.z = *height;
            v->m_normal.x = normals[0] * 0.0078740157f;
            v->m_normal.y = normals[1] * 0.0078740157f;
            v->m_normal.z = normals[2] * 0.0078740157f;

            v->m_color = VertexColor(this->vertexShading, shading, redFirst);
            height++;
            v++;
            normals += 3;
            shading++;
        }

        if (row < TERRAIN_TILES_PER_CHUNK_AXIS) {
            float innerX = row * stepX + halfStepY;

            for (int32_t col = 0; col < TERRAIN_TILES_PER_CHUNK_AXIS; col++) {
                v->m_position.x = innerX;
                v->m_position.y = col * stepY + halfStepX;
                v->m_position.z = *height;
                v->m_normal.x = normals[0] * 0.0078740157f;
                v->m_normal.y = normals[1] * 0.0078740157f;
                v->m_normal.z = normals[2] * 0.0078740157f;

                v->m_color = VertexColor(this->vertexShading, shading, redFirst);
                height++;
                v++;
                normals += 3;
                shading++;
            }
        }
    }
}

void CMapChunk::CreateIndices(uint16_t* buf, CGxBatch* batch) {
    int32_t baseVertex = batch->m_maxIndex ? batch->m_maxIndex + 1 : 0;
    int16_t count = this->CreateIndices(reinterpret_cast<char*>(buf), baseVertex);

    uint16_t minIndex = batch->m_minIndex;

    if (minIndex >= baseVertex) {
        minIndex = baseVertex;
    }

    batch->m_minIndex = minIndex;

    int32_t maxIndex = CMapRenderChunk::s_chunkBatch.m_maxIndex + baseVertex;

    if (batch->m_maxIndex > maxIndex) {
        maxIndex = batch->m_maxIndex;
    }

    batch->m_maxIndex = maxIndex;
    batch->m_count += count;
}

void CMapChunk::CreateBounds() {
    int32_t tileX = this->cOffset.x;
    int32_t tileY = this->cOffset.y;

    this->bbox.b.x = 17066.666f - 33.333332f * (tileY + 1);
    this->bbox.t.x = 17066.666f - 33.333332f * tileY;
    this->bbox.b.y = 17066.666f - 33.333332f * (tileX + 1);
    this->bbox.t.y = 17066.666f - 33.333332f * tileX;
    this->bbox.b.z = FLT_MAX;
    this->bbox.t.z = -FLT_MAX;

    const float* h = this->height;
    int count = 29;
    do {
        for (int i = 0; i < 5; i++) {
            float height = h[i];
            if (this->bbox.b.z > height)
                this->bbox.b.z = height;
            if (this->bbox.t.z < height)
                this->bbox.t.z = height;
        }
        h += 5;
    } while (--count);

    this->bbox.b.z += this->topLeftCoords.z;
    this->bbox.t.z += this->topLeftCoords.z;

    this->sphere.c.x = (this->bbox.b.x + this->bbox.t.x) * 0.5f;
    this->sphere.c.y = (this->bbox.b.y + this->bbox.t.y) * 0.5f;
    this->sphere.c.z = (this->bbox.b.z + this->bbox.t.z) * 0.5f;

    this->bbox2 = this->bbox;

    float ex = this->bbox.t.x - this->sphere.c.x;
    float ey = this->bbox.t.y - this->sphere.c.y;
    float ez = this->bbox.t.z - this->sphere.c.z;
    this->sphere.r = CMath::sqrt_(ex * ex + ey * ey + ez * ez);
}

void CMapChunk::Batch() {
    if (this->bLoaded) {
        return;
    }

    STORM_ASSERT(m_renderChunk == nullptr);

    if (CMap::enableChunkBatching) {
        CMapArea* area = static_cast<CMapArea*>(this->m_parentLinkList.Head()->ref);

        C2iVector pos;
        pos.x = this->aIndex.x & ~1;
        pos.y = this->aIndex.y & ~1;
        area->BatchChunks(pos);
    } else {
        this->AllocRenderChunkAndBatch();
        this->bLoaded = 1;
    }
}

void CMapChunk::CreateVertices(char* buf, int32_t vertexOffset, const C3Vector& offset) {
    if (CMap::enableTerrainShaderVertex) {
        if (CMapRenderChunk::s_gxBufVertexFormat == GxVBF_PN) {
            this->CreateVerticesWorld(reinterpret_cast<CGxVertexPN*>(buf) + vertexOffset, offset);
        } else {
            this->CreateVerticesWorld(reinterpret_cast<CGxVertexPNC*>(buf) + vertexOffset, offset);
        }
    } else if (CMapRenderChunk::s_gxBufVertexFormat == GxVBF_PN) {
        this->CreateVerticesLocal(reinterpret_cast<CGxVertexPN*>(buf));
    } else {
        this->CreateVerticesLocal(reinterpret_cast<CGxVertexPNC*>(buf));
    }
}

void CMapChunk::GetLiquidBounds(CAaBox& box) const {
    box.t = this->bbox.t;
    box.b = this->bbox.b;

    CChunkLiquid* liquid = const_cast<CMapChunk*>(this)->liquidsList.Head();

    if (liquid) {
        box.t.z = liquid->m_height.h;
        box.b.z = liquid->m_height.l;

        do {
            box.t.z = liquid->m_height.h >= box.t.z ? liquid->m_height.h : box.t.z;
            box.b.z = liquid->m_height.l <= box.b.z ? liquid->m_height.l : box.b.z;
            liquid = const_cast<CMapChunk*>(this)->liquidsList.Next(liquid);
        } while (liquid);
    }
}

bool CMapChunk::GetLiquidHeight(const C2Vector& pos, float* height) const {
    int32_t x = CMath::fint_(pos.x - 0.5f);
    int32_t y = CMath::fint_(pos.y - 0.5f);

    C2iVector tile;
    tile.x = x & 7;
    tile.y = y & 7;

    C2Vector frac(pos.x - x, pos.y - y);

    for (CChunkLiquid* liquid = const_cast<CMapChunk*>(this)->liquidsList.Head(); liquid; liquid = const_cast<CMapChunk*>(this)->liquidsList.Next(liquid)) {
        if (liquid->TileExists(tile.x, tile.y) && liquid->GetHeight(frac, tile, *height)) {
            return true;
        }
    }

    return false;
}

/// A liquid that names a row of LiquidObject is what the tables say it is. One they do not know, or whose vertices its file does not tell, is held
/// and not made: it is neither drawn nor found by the queries.
static bool IsKnown(const TerrainLiquid& liquid) {
    return liquid.vertexKind != TerrainLiquid::KIND_UNKNOWN && (g_liquidTypeDB.GetRecord(liquid.type) || WaterDraw::IsWater(liquid.type));
}

/// The kind of vertices the material of a liquid takes. The materials know none with both coordinates and depths: such vertices are read as the
/// one of the two that the material of the liquid draws.
static int32_t VertexFormatOf(const TerrainLiquid& liquid, uint32_t type) {
    if (liquid.vertexKind != TerrainLiquid::KIND_HEIGHT_COORDS_DEPTH) {
        return liquid.vertexKind;
    }

    const LiquidTypeRec* const row = g_liquidTypeDB.GetRecord(static_cast<int32_t>(type));
    const LiquidMaterialRec* const material = row ? g_liquidMaterialDB.GetRecord(row->m_materialID) : nullptr;
    return material && material->m_lvf == LIQUID_VERTEX_HEIGHT_TEXCOORD ? LIQUID_VERTEX_HEIGHT_TEXCOORD : LIQUID_VERTEX_HEIGHT_DEPTH;
}

void CMapChunk::CreateLiquids() {
    CChunkLiquid* liquid = this->liquidsList.Head();

    while (liquid) {
        liquid->chunkLink.Unlink();
        liquid->Purge();
        CMap::FreeChunkLiquid(liquid);
        liquid = this->liquidsList.Next(liquid);
    }

    for (const TerrainLiquid& data : this->tile->liquids.subspan(this->data->firstLiquid, this->data->liquidCount)) {
        if (data.object && !IsKnown(data)) {
            continue;
        }

        // A fog over the ground is not water: nothing draws it as a fog yet, and as a sheet of water it would be wrong.
        if (!data.oldKind && LiquidIsFog(data.type)) {
            continue;
        }

        CChunkLiquid* chunkLiquid = CMap::AllocChunkLiquid();
        this->liquidsList.LinkToTail(chunkLiquid);
        chunkLiquid->owner = this;
        chunkLiquid->topLeftCoords = this->topLeftCoords;
        chunkLiquid->m_height.l = data.minLevel;
        chunkLiquid->m_height.h = data.maxLevel;
        chunkLiquid->fileObject = data.object;
        chunkLiquid->tileBegin.x = data.y;
        chunkLiquid->tileBegin.y = data.x;
        chunkLiquid->tileEnd.x = data.y + data.height;
        chunkLiquid->tileEnd.y = data.x + data.width;

        if (data.oldKind) {
            // One of the four old kinds: its row is the kind's own, but for the lava of one map, and its vertices are
            // of the kind its material draws.
            uint32_t type = LIQUID_TYPE_WATER + data.type - 1;

            if (s_mapId == MAP_EXPANSION01 && data.type - 1 == LIQUID_BASIC_TYPE_MAGMA) {
                type = LIQUID_TYPE_GREEN_LAVA;
            }

            LiquidTypeRec* typeRec = g_liquidTypeDB.GetRecord(type);
            LiquidMaterialRec* materialRec = g_liquidMaterialDB.GetRecord(typeRec->m_materialID);
            chunkLiquid->type = type;
            chunkLiquid->fileType = type;
            chunkLiquid->vertexFormat = materialRec->m_lvf;
            chunkLiquid->tiles = data.oldCells.data();
            chunkLiquid->cells = 0;
        } else {
            chunkLiquid->type = KnownLiquidType(data.type);
            chunkLiquid->fileType = data.type;
            chunkLiquid->vertexFormat = VertexFormatOf(data, chunkLiquid->type);
            chunkLiquid->tiles = nullptr;
            chunkLiquid->cells = data.cells;
        }

        void* mem = SMemAlloc(sizeof(Liquid::CTerrainVertexData), __FILE__, __LINE__, 0);
        chunkLiquid->m_vtxData = mem ? new (mem) Liquid::CTerrainVertexData(data, chunkLiquid->vertexFormat) : nullptr;
        chunkLiquid->CreateVertXY();
    }

    if (!this->liquidsList.Head()) {
        this->liquidBounds.b = C3Vector(FLT_MAX, FLT_MAX, FLT_MAX);
        this->liquidBounds.t = C3Vector(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    } else {
        this->GetLiquidBounds(this->liquidBounds);
    }
}

void CMapChunk::CullAndBucketChunk() {
    if (this->liquidBounds.t.x < this->liquidBounds.b.x || CWorldScene::FrustumCull(&this->liquidBounds)) {
        return;
    }

    int32_t index = CMapChunk::cornerVertexIndex[CMapChunk::farCornerIndex];
    float camZ = CWorldScene::s_activeWorldView.z;
    C3Vector corner(CMapChunk::vertexList[index].x + this->topLeftCoords.x, CMapChunk::vertexList[index].y + this->topLeftCoords.y, this->height[index] + this->topLeftCoords.z);

    for (CChunkLiquid* liquid = this->liquidsList.Head(); liquid; liquid = this->liquidsList.Next(liquid)) {
        CAaBox box;
        liquid->GetAaBox(box);

        if (!CWorldScene::FrustumCull(&box)) {
            corner.z = (camZ <= liquid->m_height.h ? camZ : liquid->m_height.h) < liquid->m_height.l ? liquid->m_height.l : (camZ > liquid->m_height.h ? liquid->m_height.h : camZ);
            CWorldScene::AddToDistanceBucket(liquid, corner);
        }
    }
}

CMapChunk::CMapChunk() {
    this->aIndex.x = 0;
    this->aIndex.y = 0;
    this->sOffset.x = 0;
    this->sOffset.y = 0;
    this->cOffset.x = 0;
    this->cOffset.y = 0;
    this->sphere.r = 0.0f;
    this->sphere.c = C3Vector(0.0f, 0.0f, 0.0f);
    this->link.m_prevLink = nullptr;
    this->link.m_next = nullptr;
    this->sortListLink.m_prevLink = nullptr;
    this->sortListLink.m_next = nullptr;
    this->doodadDefLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->mapObjDefLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->entityLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->lightLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->soundHandleList.SetLinkOffset(0);
    this->AddType(CMapBaseObj::Type_Chunk);
    this->distToCamera = 0.0f;
    this->flags = static_cast<MapObjFlag>(this->flags | MAPOBJ_FLAG_UNPLACED);
    this->detailDoodadInst = nullptr;
    this->m_renderChunk = nullptr;
    this->tile = nullptr;
    this->data = nullptr;
    this->height = nullptr;
    this->vertexShading = nullptr;
    this->normals = nullptr;
    this->shadowMap = nullptr;
    this->number = TERRAIN_NO_CHUNK_NUMBER;
    this->bLoaded = 0;
}

void CMapChunk::CreateSoundEmitters() {
    if (!this->soundHandleList.IsEnd(this->soundHandleList.Head())) {
        return;
    }

    for (const TerrainSoundEmitter& emitter : this->tile->emitters.subspan(this->data->firstEmitter, this->data->emitterCount)) {
        SI2SoundHandle* object = new (__FILE__, __LINE__) SI2SoundHandle();
        this->soundHandleList.LinkToTail(object);

        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_coneOrientation = &emitter.size;
        properties.m_forceLoop = 1;
        SI2::PlaySoundKit(emitter.sound, &emitter.position, object, &properties, 0, nullptr, 1, 0);
    }
}

void CMapChunk::Create(const TerrainTile& tile, const TerrainChunk& data) {
    STORM_ASSERT(CMap::bActive);

    const size_t index = static_cast<size_t>(&data - tile.chunks.data());
    this->tile = &tile;
    this->data = &data;
    this->height = tile.heights.data() + index * TERRAIN_HEIGHTS_PER_CHUNK;
    this->normals = tile.normals.data() + index * TERRAIN_HEIGHTS_PER_CHUNK * 3;
    this->vertexShading = data.colors != TerrainChunk::NONE ? tile.colors.data() + data.colors : nullptr;
    this->shadowMap = data.shadows != TerrainChunk::NONE ? tile.shadows.data() + data.shadows : nullptr;
    this->layers = tile.DrawnLayers(data);

    this->areaId = data.area;
    this->topLeftCoords.x = 17066.666f - this->cOffset.y * 33.333332f;
    this->topLeftCoords.y = 17066.666f - this->cOffset.x * 33.333332f;
    this->topLeftCoords.z = data.baseHeight;

    this->CreateBounds();
    this->CreateLiquids();
    this->CreateSoundEmitters();

    this->flags = MAPOBJ_FLAG_NONE;

    if (data.flags & TerrainChunk::F_IMPASSABLE) {
        this->flags = MAPOBJ_FLAG_IMPASSABLE;
    }

    CMapArea* area = static_cast<CMapArea*>(this->m_parentLinkList.Head()->ref);
    this->CreateRefs();
    area->SetChunk(this->aIndex.x, this->aIndex.y, this);
    this->flags = static_cast<MapObjFlag>(this->flags | MAPOBJ_FLAG_PREPARED);
    TerrainChunkNumbers::Made(*this);
}

void CMapChunk::CreateRefs() {
    const TerrainTile& tile = *this->tile;
    C3Vector center(17066.666f, 17066.666f, 0.0f);
    const std::span<const uint32_t> doodadRefs = tile.refs.subspan(this->data->firstRef, this->data->doodadCount);
    const std::span<const uint32_t> buildingRefs = tile.refs.subspan(this->data->firstRef + this->data->doodadCount, this->data->buildingCount);
    const CMapArea* const area = static_cast<CMapArea*>(this->m_parentLinkList.Head()->ref);
    char fileName[260];

    for (const uint32_t ref : buildingRefs) {
        const BuildingPlacement* def = &tile.buildings[ref];

        // A building whose file nothing names is left out, and nothing else with it.
        if (!CMap::PlacedFileName(tile, def->file, def->name, "wmo", area, fileName, sizeof(fileName))) {
            continue;
        }

        if (def->flags & BuildingPlacement::F_DESTROYABLE) {
            if (def->uniqueId != 0x5476ED || CMap::mapObjDefHash.Ptr(0x5476ED, CMap::s_mapObjDefHashKey)) {
                continue;
            }

            CDestructibleProxy* node = CMap::destructibleProxies.Head();

            while (!CMap::destructibleProxies.IsEnd(node) && node->m_uniqueId != def->uniqueId) {
                node = CMap::destructibleProxies.RawNext(node);
            }

            if (!CMap::destructibleProxies.IsEnd(node)) {
                continue;
            }

            CDestructibleProxy proxy;
            C3Vector b(center.x - def->extents.t.z, center.y - def->extents.t.x, center.z + def->extents.b.y);
            C3Vector t(center.x - def->extents.b.z, center.y - def->extents.b.x, center.z + def->extents.t.y);
            proxy.m_sphere.c = b + t;
            proxy.m_sphere.c *= 0.5f;
            proxy.m_uniqueId = def->uniqueId;
            proxy.m_sphere.r = CMath::sqrt_((t - proxy.m_sphere.c).SquaredMag());

            if (proxy.m_sphere.r < 0.001f) {
                proxy.m_sphere.r = 50.0f;
                SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Destructible building WMO(%s) has invalid geobox", fileName);
            }

            World::FindOrCreateDestructibleProxy(&proxy);
        } else {
            CMapObjDef* mapObjDef = CMap::CreateMapObjDef(fileName, *def, &center, true);
            CMapBaseObjLink* link = CMap::AllocBaseObjLink(mapObjDef);
            link->ref = this;
            this->mapObjDefLinkList.LinkToTail(link);
        }
    }

    for (const uint32_t ref : doodadRefs) {
        const DoodadPlacement& def = tile.doodads[ref];

        const char* const byNumber = def.file ? CMap::FindModelByNumber(def.file) : nullptr;

        if (def.file && !byNumber) {
            continue;
        }

        CMapDoodadDef* doodadDef = CMap::CreateDoodadDef(def.file ? byNumber : tile.Name(def.name), def, &center);
        STORM_ASSERT(doodadDef);
        CMapBaseObjLink* link = CMap::AllocBaseObjLink(doodadDef);
        link->ref = this;
        this->doodadDefLinkList.LinkToTail(link);
        doodadDef->diffuseLightScale = 1.0f;
        doodadDef->flags = static_cast<MapObjFlag>(doodadDef->flags | MAPOBJ_FLAG_EXTERIOR);

        if (doodadDef->flags & MAPOBJ_FLAG_PREPARED) {
            CMapDoodadDef::ExtendBounds(doodadDef, this);
        }
    }

    PlacedObjects::Place(*this);
}

void CMapChunk::UpdateLights() {
    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link; link = this->doodadDefLinkList.Next(link)) {
        link->owner->flags = static_cast<MapObjFlag>(link->owner->flags | MAPOBJ_FLAG_UNPLACED);
    }

    for (CMapBaseObjLink* link = this->entityLinkList.Head(); link; link = this->entityLinkList.Next(link)) {
        link->owner->flags = static_cast<MapObjFlag>(link->owner->flags | MAPOBJ_FLAG_UNPLACED);
    }
}

bool CMapChunk::CanMergeChunkLayers(CMapChunk* chunkA, CMapChunk* chunkB) {
    chunkB->bLoaded = 1;
    chunkA->bLoaded = 1;

    if (CMap::s_map.BigWeights()) {
        size_t count = chunkB->layers.size();

        for (const TerrainLayer& layerA : chunkA->layers) {
            if (layerA.flags & TerrainLayer::F_NO_MERGE_MASK) {
                return false;
            }

            bool found = false;

            for (const TerrainLayer& layerB : chunkB->layers) {
                if (layerB.flags & TerrainLayer::F_NO_MERGE_MASK) {
                    return false;
                }

                if (layerB.texture == layerA.texture) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                count++;
            }
        }

        return count <= 4;
    }

    const size_t layerCount = chunkA->layers.size();

    if (chunkB->layers.size() != layerCount) {
        return false;
    }

    for (size_t i = 0; i < layerCount; i++) {
        const TerrainLayer& layerA = chunkA->layers[i];
        const TerrainLayer& layerB = chunkB->layers[i];

        if ((layerA.flags & TerrainLayer::F_ANIMATED_OR_OVERBRIGHT) || (layerB.flags & TerrainLayer::F_ANIMATED_OR_OVERBRIGHT) || layerB.texture != layerA.texture) {
            return false;
        }
    }

    return true;
}

CMapChunk::~CMapChunk() {
    STORM_ASSERT(detailDoodadInst == nullptr);
    STORM_ASSERT(m_refCount == 0);
    STORM_ASSERT(m_renderChunk == nullptr);
    STORM_ASSERT(liquidsList.Head() == nullptr);
}
