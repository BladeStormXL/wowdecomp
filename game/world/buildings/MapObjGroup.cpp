#include "game/world/buildings/BuildingAmbient.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/buildings/BuildingDraw.h"
#include "game/world/buildings/BuildingLights.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/buildings/StockBuildingLight.h"
#include "engine/storm/storm.h"
#include "game/world/map/MapDefs.h"
#include "game/world/queries/BspQuery_SegmentLink.h"
#include "game/world/map/CMap.h"
#include "engine/math/geometry/CFacet.h"
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <iterator>
#include <span>
#include <vector>
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "game/world/buildings/CMapObj.h"
#include <cmath>
#include <malloc.h>
#include "engine/math/C2iVector.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CWFrustum.h"
#include "engine/math/NTempest.h"
#include "game/data/dbc/DBClient.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "game/world/World.h"
#include "game/world/buildings/MapObjDef.h"
#include "engine/graphics/device/Gx.h"
#include "engine/services/AsyncFile.h"

VBBList CMapObjGroup::vertexVBList;

VBBList CMapObjGroup::indexVBList;

std::vector<uint32_t> BspQuery::testFaces;
std::vector<uint32_t> BspQuery::hitFaces;

bool BspQuery::RayHitsFace(const C3Ray& ray, uint32_t face, float* t) const {
    const BuildingFaces& faces = this->m_group->faces;

    if (faces.indices32.empty()) {
        return NTempest::Intersect(ray, this->m_group->positions.data(), &faces.indices16[3 * face], t, nullptr, 0.002f);
    }

    return NTempest::Intersect(ray, this->m_group->positions.data(), &faces.indices32[3 * face], t, nullptr, 0.002f);
}

uint32_t World::TriData::statusFlags;

uint32_t World::TriData::nBatches;

uint32_t World::TriData::faceIndexCursor;

uint32_t World::TriData::indexCursor;

uint32_t World::TriData::matrixPoolCount;

uint32_t World::TriData::faceIndexPool[WORLD_TRI_POOL_LIMITS::TRI_QUERY_FACE_INDEX_CAPACITY];

uint16_t World::TriData::indexPool[WORLD_TRI_POOL_LIMITS::TRI_QUERY_INDEX_CAPACITY];

World::TriData::Batch World::TriData::batches[WORLD_TRI_POOL_LIMITS::TRI_QUERY_BATCH_CAPACITY];

C44Matrix World::TriData::matrixPool[WORLD_TRI_POOL_LIMITS::TRI_QUERY_MATRIX_CAPACITY];

int32_t CMapObjGroup::GetLiquidType() const {
    return this->liquidType;
}

void BspQuery_Segment::operator()(uint32_t face) {
    // The file had the flags of a face and its material in two bytes, and the test read them as one number: the
    // two high bits of what is ignored were so compared with the low bits of the material. Kept as it was.
    uint16_t materialId = this->m_group->faces.material[face];
    uint16_t polyBits = static_cast<uint16_t>((this->m_group->faces.flags[face] & 0xFF) | ((materialId & 0xFF) << 8));

    if (this->faceIgnoreFlags & polyBits) {
        return;
    }

    uint16_t ignoreMask = (materialId == BuildingFace::NO_MATERIAL || !this->materials[materialId].blendMode) ? BuildingFace::IGNORE_OPAQUE : BuildingFace::IGNORE_BLENDED;

    if (this->faceIgnoreFlags & ignoreMask) {
        return;
    }

    BspQuery::testFaces.push_back(face);
    this->m_group->faces.flags[face] |= BuildingFace::F_COLLIDE_HIT;

    float t = 0.0f;

    if (!this->RayHitsFace(this->ray, face, &t)) {
        return;
    }

    if (t < 0.0f || t > this->maxT) {
        return;
    }

    this->maxT = t;
    BspQuery::hitFaces.assign(1, face);
    *this->hitT = t * this->oosegMag;

    if (*this->hitT > this->origHitT) {
        *this->hitT = this->origHitT;
    }
}

bool BspQuery_Segment::GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node) {
    if (!g_BspDigestCache) {
        return false;
    }

    CAaBspNodeDigest* digest = g_BspDigestCache->GetDigest(aaBsp, node, *this->m_group);

    if (!digest) {
        return false;
    }

    float maxX = this->seg.end.x;
    float maxY = this->seg.end.y;
    float minX = this->seg.start.x;
    float maxZ = this->seg.end.z;

    if (minX > maxX) {
        minX = this->seg.end.x;
        maxX = this->seg.start.x;
    }

    float minY = this->seg.start.y;

    if (minY > maxY) {
        minY = this->seg.end.y;
        maxY = this->seg.start.y;
    }

    float minZ = this->seg.start.z;

    if (minZ > maxZ) {
        minZ = this->seg.end.z;
        maxZ = this->seg.start.z;
    }

    minX -= 0.01f;
    maxX += 0.01f;
    minY -= 0.01f;
    maxY += 0.01f;
    minZ -= 0.01f;
    maxZ += 0.01f;

    uint8_t outcodes[450];

    for (uint32_t i = 0; i < digest->m_nVertices; i++) {
        const C3Vector& vertex = digest->m_vertices[i];
        uint8_t code = 0;

        if (minX > vertex.x) {
            code = 0x20;
        }

        if (maxX < vertex.x) {
            code |= 0x10;
        }

        if (minY > vertex.y) {
            code |= 0x8;
        }

        if (maxY < vertex.y) {
            code |= 0x4;
        }

        if (minZ > vertex.z) {
            code |= 0x2;
        }

        if (maxZ < vertex.z) {
            code |= 0x1;
        }

        outcodes[i] = code;
    }

    for (uint32_t i = 0; i < digest->m_nFaces; i++) {
        uint16_t ignore = this->faceIgnoreFlags;
        uint32_t face = digest->m_faceIndices[i];

        if (ignore & digest->m_faceFlags[i]) {
            continue;
        }

        uint16_t materialId = this->m_group->faces.material[face];

        if (ignore & (this->m_group->faces.flags[face] & BuildingFace::F_QUERY_MASK)) {
            continue;
        }

        uint16_t ignoreMask = (materialId == BuildingFace::NO_MATERIAL || !this->materials[materialId].blendMode) ? BuildingFace::IGNORE_OPAQUE : BuildingFace::IGNORE_BLENDED;

        if (ignore & ignoreMask) {
            continue;
        }

        BspQuery::testFaces.push_back(face);
        this->m_group->faces.flags[face] |= BuildingFace::F_COLLIDE_HIT;

        const uint16_t* verts = &digest->m_faceVertexIndices[3 * i];

        if (outcodes[verts[0]] & outcodes[verts[1]] & outcodes[verts[2]] & 0x3F) {
            continue;
        }

        float t = 0.0f;

        if (!NTempest::Intersect(this->ray, digest->m_vertices, verts, &t, nullptr, 0.002f)) {
            continue;
        }

        if (t < 0.0f || t > this->maxT) {
            continue;
        }

        this->maxT = t;
        BspQuery::hitFaces.assign(1, face);
        *this->hitT = t * this->oosegMag;

        if (*this->hitT > this->origHitT) {
            *this->hitT = this->origHitT;
        }
    }

    return true;
}

BspQuery::~BspQuery() {
    for (uint32_t face : BspQuery::testFaces) {
        this->m_group->faces.flags[face] &= ~BuildingFace::F_COLLIDE_HIT;
    }

    BspQuery::hitFaces.clear();
    BspQuery::testFaces.clear();
}

World::TriData::Batch* __stdcall World::TriData::AllocBatch(uint32_t indexCount, uint32_t faceCount) {
    if (World::TriData::nBatches + 1 >= WORLD_TRI_POOL_LIMITS::TRI_QUERY_BATCH_CAPACITY || indexCount + World::TriData::indexCursor >= WORLD_TRI_POOL_LIMITS::TRI_QUERY_INDEX_CAPACITY || faceCount + World::TriData::faceIndexCursor >= WORLD_TRI_POOL_LIMITS::TRI_QUERY_FACE_INDEX_CAPACITY) {
        World::TriData::statusFlags |= WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_OVERFLOW;
        return nullptr;
    }

    Batch* batch = &World::TriData::batches[World::TriData::nBatches++];
    batch->matrix = nullptr;
    batch->vertices = nullptr;
    batch->normalList = nullptr;
    batch->heights = nullptr;
    batch->vertexIndices = nullptr;
    batch->faceIndices = nullptr;
    batch->indexCount = 0;
    batch->faceCount = 0;
    batch->minVertexIndex = 0;
    batch->maxVertexIndex = 0;
    batch->def = nullptr;
    batch->minVertexIndex = 0xFFFF;

    return batch;
}

static uint8_t CullLiquidVertexZ(const CAaBox& box, const C3Vector& vertex) {
    float below = vertex.z - box.b.z + 0.019444443f;
    float above = box.t.z - vertex.z + 0.019444443f;
    return ((*reinterpret_cast<uint32_t*>(&below) >> 29) & 0x4) | ((*reinterpret_cast<uint32_t*>(&above) >> 26) & 0x20);
}

BspQuery_Segment::BspQuery_Segment(BuildingGroup& group, const C3Segment& seg, float* hitT, uint16_t faceIgnoreFlags, const BuildingMaterial* materials) {
    STORM_ASSERT(hitT);

    this->m_group = &group;
    this->m_overflowFlags = nullptr;
    this->hitT = hitT;
    this->seg.start = C3Vector(0.0f, 0.0f, 0.0f);
    this->seg.end = C3Vector(0.0f, 0.0f, 0.0f);
    this->ray.origin = C3Vector(0.0f, 0.0f, 0.0f);
    this->ray.dir = C3Vector(0.0f, 0.0f, 0.0f);
    this->materials = materials;
    this->faceIgnoreFlags = faceIgnoreFlags | BuildingFace::F_COLLIDE_HIT;
    this->unused_0054 = CMap::s_useSSE;
    this->ray.origin = seg.start;
    this->ray.dir = C3Vector(seg.end.x - seg.start.x, seg.end.y - seg.start.y, seg.end.z - seg.start.z);

    float length = CMath::sqrt_(this->ray.dir.z * this->ray.dir.z + this->ray.dir.y * this->ray.dir.y + this->ray.dir.x * this->ray.dir.x);
    this->maxT = *hitT * length;
    this->seg = seg;
    this->origHitT = *hitT;

    float inv = 1.0f / length;
    this->oosegMag = inv;
    this->ray.dir.x = this->ray.dir.x * inv;
    this->ray.dir.y = this->ray.dir.y * inv;
    this->ray.dir.z = inv * this->ray.dir.z;
}

void CMapObjGroup::GetTrisFromQuery(World::TriData* triData, BspQuery& q, CMapObjDef* mapObjDef, uint32_t statusFlags) {
    if (CWorld::enables & Enables::Enable_CollisionDebug) {
        for (uint32_t i = 0; i < BspQuery::testFaces.size(); i++) {
            uint32_t base = 3 * BspQuery::testFaces[i];
            C3Vector c = this->data->positions[this->data->faces.Corner(base + 2)] * mapObjDef->mat;
            C3Vector b = this->data->positions[this->data->faces.Corner(base + 1)] * mapObjDef->mat;
            C3Vector a = this->data->positions[this->data->faces.Corner(base)] * mapObjDef->mat;
            CFacet facet(a, b, c);
            CImVector color;
            *reinterpret_cast<uint32_t*>(&color) = 0x7FFF0000;
            CMap::TestQueryAdd(facet, color, nullptr);
        }

        for (uint32_t i = 0; i < BspQuery::hitFaces.size(); i++) {
            uint32_t base = 3 * BspQuery::hitFaces[i];
            C3Vector c = this->data->positions[this->data->faces.Corner(base + 2)] * mapObjDef->mat;
            C3Vector b = this->data->positions[this->data->faces.Corner(base + 1)] * mapObjDef->mat;
            C3Vector a = this->data->positions[this->data->faces.Corner(base)] * mapObjDef->mat;
            CFacet facet(a, b, c);
            CImVector color;
            *reinterpret_cast<uint32_t*>(&color) = 0x7F00FF00;
            CMap::TestQueryAdd(facet, color, nullptr);
        }
    }

    World::TriData::statusFlags |= statusFlags;

    uint32_t hitCount = static_cast<uint32_t>(BspQuery::hitFaces.size());

    // The triangles are given with corners of 16 bits: a group that needs wider ones gives none, not wrong ones.
    if (!hitCount || !this->data->faces.FitsCorners16()) {
        return;
    }

    World::TriData::Batch* batch = World::TriData::AllocBatch(3 * hitCount, hitCount);

    if (!batch) {
        return;
    }

    batch->def = mapObjDef;

    uint16_t* indices;

    if (World::TriData::indexCursor + 3 * hitCount >= WORLD_TRI_POOL_LIMITS::TRI_QUERY_INDEX_CAPACITY) {
        World::TriData::statusFlags |= WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_OVERFLOW;
        indices = nullptr;
    } else {
        indices = &World::TriData::indexPool[World::TriData::indexCursor];
        World::TriData::indexCursor += 3 * hitCount;
    }

    uint32_t* tris;

    if (World::TriData::faceIndexCursor + hitCount >= WORLD_TRI_POOL_LIMITS::TRI_QUERY_FACE_INDEX_CAPACITY) {
        World::TriData::statusFlags |= WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_OVERFLOW;
        tris = nullptr;
    } else {
        tris = &World::TriData::faceIndexPool[World::TriData::faceIndexCursor];
        World::TriData::faceIndexCursor += hitCount;
    }

    batch->matrix = &mapObjDef->mat;
    batch->vertices = this->data->positions.data();
    batch->normalList = this->data->normals.data();
    STORM_ASSERT(tris);
    batch->faceCount = hitCount;
    STORM_ASSERT(indices);
    batch->indexCount = 3 * hitCount;

    uint16_t* out = indices;

    for (uint32_t i = 0; i < BspQuery::hitFaces.size(); i++) {
        uint32_t face = BspQuery::hitFaces[i];
        tris[i] = face;

        for (uint32_t j = 0; j < 3; j++) {
            uint16_t index = static_cast<uint16_t>(this->data->faces.Corner(3 * face + j));
            *out++ = index;

            if (index < batch->minVertexIndex) {
                batch->minVertexIndex = index;
            }

            if (index > batch->maxVertexIndex) {
                batch->maxVertexIndex = index;
            }
        }
    }

    batch->vertexIndices = indices;
    batch->faceIndices = tris;
}

void VBBList::Block::Set(uint32_t itemSize, uint32_t itemCount, uint32_t offset) {
    STORM_ASSERT(this->bufPool==NULL);

    this->capacity = itemCount * itemSize;
    this->offset = offset;

    uint32_t index = offset;
    uint32_t remainder = offset - offset / itemSize * itemSize;

    if (remainder) {
        index = itemSize - remainder + offset;
    }

    GxBufBaseSet(this->buf, index);
    GxBufSizeSet(this->buf, itemSize, itemCount - 1);
    this->buf->m_hasData = 0;
}

void CMapObjGroup::FillVertexVB(CGxBuf* buf, EGxVertexBufferFormat format) {
    if (format == GxVBF_PNCT) {
        CGxVertexPNCT* vertex = reinterpret_cast<CGxVertexPNCT*>(g_theGxDevicePtr->BufLock(buf));

        if (!this->data->colors.empty()) {
            for (uint32_t i = 0; i < static_cast<uint32_t>(this->data->positions.size()); i++, vertex++) {
                vertex->m_position = this->data->positions[i];
                vertex->m_normal = this->data->normals[i];
                const CImVector& source = this->data->colors[i];
                CImVector color;

                if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
                    color.b = source.r;
                    color.g = source.g;
                    color.r = source.b;
                    color.a = source.a;
                } else {
                    color = source;
                }

                vertex->m_color = color;
                vertex->m_texture = this->TexCoord(i);
            }
        } else {
            CImVector base;
            base.a = 0xFF;

            if ((this->parent->root->flags & BuildingRoot::UNIFIED_RENDER) || this->parent->root->filesByNumber) {
                base.b = 0;
                base.g = 0;
                base.r = 0;
            } else {
                base.b = 0x7F;
                base.g = 0x7F;
                base.r = 0x7F;
            }

            for (uint32_t i = 0; i < static_cast<uint32_t>(this->data->positions.size()); i++, vertex++) {
                vertex->m_position = this->data->positions[i];
                vertex->m_normal = this->data->normals[i];
                CImVector color;

                if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
                    color.b = base.r;
                    color.g = base.g;
                    color.r = base.b;
                    color.a = 0xFF;
                } else {
                    color = base;
                }

                vertex->m_color = color;
                vertex->m_texture = this->TexCoord(i);
            }
        }

        g_theGxDevicePtr->BufUnlock(buf, 0);
        buf->m_hasData = 1;
        return;
    }

    if (format != GxVBF_PNC2T2) {
        return;
    }

    CGxVertexPNC2T2* vertex = reinterpret_cast<CGxVertexPNC2T2*>(g_theGxDevicePtr->BufLock(buf));
    const bool newer = this->parent->root->filesByNumber;
    // The programs of the newer buildings mix the second layer by the alpha of the second colour: without one the first layer shows alone.
    const CImVector none(0, 0, 0, newer ? 0xFF : 0);
    // The rest of it is read by none of them, whatever the file has there: it is the light of the lamps.
    const auto secondColor = [&](uint32_t i) {
        const CImVector file = this->data->colors2.empty() ? none : this->data->colors2[i];

        if (!newer) {
            return file;
        }

        const CImVector lamps = this->lampColors.empty() ? CImVector() : this->lampColors[i];
        return CImVector(lamps.b, lamps.g, lamps.r, file.a);
    };

    if (!this->data->colors.empty()) {
        for (uint32_t i = 0; i < static_cast<uint32_t>(this->data->positions.size()); i++, vertex++) {
            vertex->m_position = this->data->positions[i];
            vertex->m_normal = this->data->normals[i];
            const CImVector& source = this->data->colors[i];
            CImVector color0;

            if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
                color0.b = source.r;
                color0.g = source.g;
                color0.r = source.b;
                color0.a = source.a;
            } else {
                color0 = source;
            }

            vertex->m_color[0] = color0;
            const CImVector extra = secondColor(i);
            CImVector color1;

            if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
                color1.b = extra.r;
                color1.g = extra.g;
                color1.r = extra.b;
                color1.a = extra.a;
            } else {
                color1 = extra;
            }

            vertex->m_color[1] = color1;
            vertex->m_texture[0] = this->TexCoord(i);

            C2Vector noTexture(0.0f, 0.0f);
            const C2Vector& texture1 = !this->data->texCoords[1].empty() ? this->data->texCoords[1][i] : noTexture;
            vertex->m_texture[1].x = texture1.x;
            vertex->m_texture[1].y = texture1.y;
        }
    } else {
        CImVector base;
        base.a = 0xFF;

        if ((this->parent->root->flags & BuildingRoot::UNIFIED_RENDER) || this->parent->root->filesByNumber) {
            base.b = 0;
            base.g = 0;
            base.r = 0;
        } else {
            base.b = 0x7F;
            base.g = 0x7F;
            base.r = 0x7F;
        }

        for (uint32_t i = 0; i < static_cast<uint32_t>(this->data->positions.size()); i++, vertex++) {
            vertex->m_position = this->data->positions[i];
            vertex->m_normal = this->data->normals[i];
            CImVector color0;

            if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
                color0.b = base.r;
                color0.g = base.g;
                color0.r = base.b;
                color0.a = 0xFF;
            } else {
                color0 = base;
            }

            vertex->m_color[0] = color0;
            const CImVector extra = secondColor(i);
            CImVector color1;

            if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
                color1.b = extra.r;
                color1.g = extra.g;
                color1.r = extra.b;
                color1.a = extra.a;
            } else {
                color1 = extra;
            }

            vertex->m_color[1] = color1;
            vertex->m_texture[0] = this->TexCoord(i);

            C2Vector noTexture(0.0f, 0.0f);
            const C2Vector& texture1 = !this->data->texCoords[1].empty() ? this->data->texCoords[1][i] : noTexture;
            vertex->m_texture[1].x = texture1.x;
            vertex->m_texture[1].y = texture1.y;
        }
    }

    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;
}

void CMapObjGroup::FillTransparencyVB(CGxBuf* buf) {
    STORM_ASSERT(!this->data->colors.empty());
    uint32_t count = this->data->batches[this->transBatchCount - 1].vertexEnd + 1;
    CGxVertexPNCT* vertex = reinterpret_cast<CGxVertexPNCT*>(g_theGxDevicePtr->BufLock(buf));

    for (uint32_t i = 0; i < count; i++, vertex++) {
        vertex->m_position = this->data->positions[i];
        vertex->m_normal = this->data->normals[i];

        CImVector gray;
        gray.b = 0x7F;
        gray.g = 0x7F;
        gray.r = 0x7F;
        gray.a = this->data->colors[i].a;
        CImVector color;

        if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
            color.b = 0x7F;
            color.g = 0x7F;
            color.r = 0x7F;
            color.a = gray.a;
        } else {
            color = gray;
        }

        vertex->m_color = color;
        vertex->m_texture = this->TexCoord(i);
    }

    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;
}

void CMapObjGroup::UploadIndexBuffer(CGxBuf* buf) {
    char* data = g_theGxDevicePtr->BufLock(buf);
    this->CopyIndices(data);
    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;
}

int32_t CMapObjGroup::FindLiquidType() const {
    int32_t count = this->liquidTiles.x * this->liquidTiles.y;

    for (int32_t i = 0; i < count; i++) {
        uint8_t type = this->data->liquid.tiles[i].flags & BuildingLiquidTile::LIQUID_TYPE_MASK;

        if (type != BuildingLiquidTile::LIQUID_TYPE_NONE) {
            return type + 1;
        }
    }

    return 0;
}

void CMapObjGroup::Init() {
    this->runtimeFlags &= ~CMapObjGroup::RUNTIME_FLAGS::RUNTIME_STATE_MASK;
    this->unused_0190 = 0.0f;
    this->flags = 0;
    this->bbox.b = C3Vector(0.0f, 0.0f, 0.0f);
    this->bbox.t = C3Vector(0.0f, 0.0f, 0.0f);
    this->unused_00D0 = 0;
    this->minimapTag = 0;
    this->parent = nullptr;
    this->asyncObject = nullptr;
    this->load = nullptr;
    this->portalStart = 0;
    this->portalCount = 0;
    for (uint32_t i = 0; i < sizeof(this->fogs) / sizeof(this->fogs[0]); i++) {
        this->fogs[i] = 0;
    }
    this->timer = 0.0f;
    this->liquidVerts.y = 0;
    this->distToCamera = FLT_MAX;
    this->liquidCorner.x = 0.0f;
    this->liquidCorner.y = 0.0f;
    this->liquidVerts.x = 0;
    this->liquidCorner.z = 0.0f;
    this->liquidMaterialId = BuildingLiquid::NO_MATERIAL;
    this->vertsBlock = nullptr;
    this->layersBlock = nullptr;
    this->firstColorsBlock = nullptr;
    this->transparencyVertsBlock = nullptr;
    this->indicesBlock = nullptr;
    this->liquidVertsBlock = nullptr;
    this->liquidIndicesBlock = nullptr;
    this->liquidVBRefCount = 0;
    this->liquidType = 0;
    this->numSharedTiles = -1;
    this->groupName = nullptr;
    this->data = std::make_unique<BuildingGroup>();
}

void CMapObjGroup::SetVertexVB() {
    EGxVertexBufferFormat format = GxVBF_PNCT;
    uint32_t vertexSize = sizeof(CGxVertexPNCT);

    if (this->runtimeFlags & CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT) {
        format = GxVBF_PNC2T2;
        vertexSize = sizeof(CGxVertexPNC2T2);
    }

    CGxBuf* buf = this->vertsBlock ? this->vertsBlock->buf : g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, vertexSize, this->VertexCount());

    if (!buf->m_hasData || !buf->m_valid) {
        this->FillVertexVB(buf, format);
    }

    GxPrimVertexPtr(buf, format);
}

void CMapObjGroup::SetTransparencyVB() {
    CGxBuf* buf = this->transparencyVertsBlock ? this->transparencyVertsBlock->buf : g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(CGxVertexPNCT), this->data->batches[this->transBatchCount - 1].vertexEnd + 1);

    if (!buf->m_hasData || !buf->m_valid) {
        this->FillTransparencyVB(buf);
    }

    GxPrimVertexPtr(buf, GxVBF_PNCT);
}

void CMapObjGroup::SetIndexVB() {
    CGxBuf* buf = this->indicesBlock ? this->indicesBlock->buf : g_theGxDevicePtr->BufStream(GxPoolTarget_Index, sizeof(uint16_t), this->IndexCount());

    if (!buf->m_hasData || !buf->m_valid) {
        this->UploadIndexBuffer(buf);
    }

    g_theGxDevicePtr->PrimIndexPtr(buf);
}

bool CMapObjGroup::PrepareBuffers(CGxBuf*& vertices, CGxBuf*& indices) {
    this->AllocVB();

    if (!this->vertsBlock || !this->indicesBlock) {
        return false;
    }

    vertices = this->vertsBlock->buf;
    indices = this->indicesBlock->buf;

    if (!vertices->m_hasData || !vertices->m_valid) {
        this->FillVertexVB(vertices, this->runtimeFlags & CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT ? GxVBF_PNC2T2 : GxVBF_PNCT);
    }

    if (!indices->m_hasData || !indices->m_valid) {
        this->UploadIndexBuffer(indices);
    }

    // Without room on the card the content is written where no draw reads it.
    return vertices->m_valid && indices->m_valid;
}

void CMapObjGroup::FillLayers(CGxBuf* buf) const {
    // Without weights the first layer shows alone.
    static constexpr uint32_t THIRD_SET = 2;
    std::vector<BuildingLayersVertex> vertices(this->data->positions.size(), { {}, CImVector(0, 0, 0xFF, 0) });

    for (size_t set = 0; set < std::size(vertices[0].texcoords); set++) {
        const std::span<const C2Vector> texcoords = this->data->texCoords[THIRD_SET + set];

        for (size_t i = 0; i < texcoords.size(); i++) {
            vertices[i].texcoords[set] = texcoords[i];
        }
    }

    for (size_t i = 0; i < this->data->layerColors.size(); i++) {
        vertices[i].weights = this->data->layerColors[i];
    }

    GxBufData(buf, vertices.data(), static_cast<uint32_t>(vertices.size() * sizeof(BuildingLayersVertex)), 0);
}

bool CMapObjGroup::PrepareLayers(CGxBuf*& layers) {
    if (!this->layersBlock) {
        CMapObjGroup::vertexVBList.AllocVBB(&this->layersBlock, sizeof(BuildingLayersVertex), this->VertexCount());
    }

    if (!this->layersBlock) {
        return false;
    }

    layers = this->layersBlock->buf;

    if (!layers->m_hasData || !layers->m_valid) {
        this->FillLayers(layers);
    }

    return layers->m_valid;
}

void CMapObjGroup::FillFirstColors(CGxBuf* buf) const {
    // The reader refuses a file with fewer than its vertices, and keeps one with more.
    const std::span<const CImVector> all = this->data->colors.first(this->VertexCount());
    std::vector<CImVector> colors(all.begin(), all.end());
    std::ranges::copy(this->doorColors, colors.begin());
    GxBufData(buf, colors.data(), static_cast<uint32_t>(colors.size() * sizeof(CImVector)), 0);
}

bool CMapObjGroup::PrepareFirstColors(CGxBuf*& colors) {
    colors = nullptr;

    if (this->doorColors.empty()) {
        return true;
    }

    if (!this->firstColorsBlock) {
        CMapObjGroup::vertexVBList.AllocVBB(&this->firstColorsBlock, sizeof(CImVector), this->VertexCount());
    }

    if (!this->firstColorsBlock) {
        return false;
    }

    colors = this->firstColorsBlock->buf;

    if (!colors->m_hasData || !colors->m_valid) {
        this->FillFirstColors(colors);
    }

    return colors->m_valid;
}

CGxBuf* CMapObjGroup::PrepareStockColors() {
    if (!this->firstColorsBlock) {
        CMapObjGroup::vertexVBList.AllocVBB(&this->firstColorsBlock, sizeof(CImVector), this->VertexCount());
    }

    if (!this->firstColorsBlock) {
        return nullptr;
    }

    CGxBuf* const buf = this->firstColorsBlock->buf;

    if (!buf->m_hasData || !buf->m_valid) {
        const std::vector<CImVector> colors = StockBuildingLight::MakeColors(*this->parent->root, *this->data);
        GxBufData(buf, colors.data(), static_cast<uint32_t>(colors.size() * sizeof(CImVector)), 0);
    }

    return buf->m_valid ? buf : nullptr;
}

void CMapObjGroup::UseTwoColors() {
    if (this->runtimeFlags & CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT) {
        return;
    }

    this->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT;

    if (this->vertsBlock) {
        CMapObjGroup::vertexVBList.FreeVBB(this->vertsBlock);
        this->vertsBlock = nullptr;
    }
}

bool CMapObjGroup::GetTris(const C3Segment& seg, float* dist, uint32_t flags, uint16_t faceIgnoreFlags, World::TriData* triData, CMapObjDef* mapObjDef) {
    BuildingMaterial* materials = this->parent->root->materials.data();
    uint32_t batchCount = World::TriData::nBatches;

    BspQuery_Segment query(*this->data, seg, dist, faceIgnoreFlags, materials);
    CAaBsp_Query_Segment<BspQuery_Segment> bspQuery;
    bspQuery.m_aaBsp = &this->aaBsp;
    bspQuery.m_f = &query;
    bspQuery.GetFaceIndices(0, seg, this->aaBsp.aaBox);
    this->GetTrisFromQuery(triData, query, mapObjDef, WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_NONE);

        if ((flags & WORLD_QUERY_LIQUID_MASK) && (this->flags & BuildingGroup::F_HAS_LIQUID)) {
        this->VectorIntersectLiquid(seg, dist, flags, triData, mapObjDef);
    }

    return World::TriData::nBatches != batchCount;
}

VBBList::Block* VBBList::AllocBlock() {
    if (this->singlePool) {
        VBBList::Block* block = this->unk_0010.Head();

        if (!block) {
            void* mem = SMemAlloc(sizeof(VBBList::Block), __FILE__, __LINE__, 0x8);
            block = mem ? new (mem) VBBList::Block : nullptr;
            this->unk_0010.LinkToTail(block);
            block->buf = g_theGxDevicePtr->BufCreate(this->pool, 0, 0, 0);
        }

        block->link.Unlink();
        block->clientPtr = nullptr;
        block->unused_0008 = 0.0f;
        block->bufPool = nullptr;
        return block;
    }

    void* mem = SMemAlloc(sizeof(VBBList::Block), __FILE__, __LINE__, 0x8);
    VBBList::Block* block = mem ? new (mem) VBBList::Block : nullptr;
    this->unk_001C.LinkToTail(block);
    block->unused_0008 = 0.0f;
    block->offset = 0;
    block->capacity = 0;
    block->clientPtr = nullptr;
    block->buf = nullptr;
    block->bufPool = nullptr;
    return block;
}

CMapObjGroup::CMapObjGroup() {
    this->liquidBatch.m_primType = static_cast<EGxPrim>(6);
    this->liquidBatch.m_start = 0;
    this->liquidBatch.m_count = 0;
    this->liquidBatch.m_minIndex = 0;
    this->liquidBatch.m_maxIndex = 0;
    this->bbox.b = C3Vector(0.0f, 0.0f, 0.0f);
    this->bbox.t = C3Vector(0.0f, 0.0f, 0.0f);
    this->liquidVerts.x = 0;
    this->liquidVerts.y = 0;
    this->liquidTiles.x = 0;
    this->liquidTiles.y = 0;
    this->liquidCorner = C3Vector(0.0f, 0.0f, 0.0f);
    this->liquidHeight = 0.0f;
    this->liquidMaxHeight = 0.0f;
    this->Init();
}

void CMapObjGroup::Initialize() {
    CMapObjGroup::vertexVBList.singlePool = 0;
    CMapObjGroup::vertexVBList.target = GxPoolTarget_Vertex;
    CMapObjGroup::vertexVBList.usage = static_cast<EGxPoolUsage>(CWorld::s_worldPoolUsage);
    CMapObjGroup::vertexVBList.pool = nullptr;
    CMapObjGroup::indexVBList.singlePool = 0;
    CMapObjGroup::indexVBList.target = GxPoolTarget_Index;
    CMapObjGroup::indexVBList.usage = static_cast<EGxPoolUsage>(CWorld::s_worldPoolUsage);
    CMapObjGroup::indexVBList.pool = nullptr;
}

void VBBList::Destroy() {
    VBBList::Block* vbb = this->unk_001C.Head();
    uint32_t count = 0;

    while (!this->unk_001C.IsEnd(vbb)) {
        VBBList::Block* next = this->unk_001C.RawNext(vbb);
        CGxBuf* buffer = vbb->buf;

        if (buffer && buffer != g_theGxDevicePtr->BufStream(buffer->m_pool->m_target, 0, 0)) {
            g_theGxDevicePtr->BufDestroy(buffer);
        }

        vbb->buf = nullptr;

        if (!this->singlePool) {
            STORM_ASSERT(vbb->bufPool != NULL);

            if (vbb->bufPool) {
                g_theGxDevicePtr->PoolDestroy(vbb->bufPool);
            }

            vbb->bufPool = nullptr;
        }

        this->unk_001C.DeleteNode(vbb);
        count++;
        vbb = next;
    }

    if (this->singlePool) {
        STORM_ASSERT(count == 1);

        vbb = this->unk_0010.Head();

        while (!this->unk_0010.IsEnd(vbb)) {
            VBBList::Block* next = this->unk_0010.RawNext(vbb);
            CGxBuf* buffer = vbb->buf;

            if (buffer && buffer != g_theGxDevicePtr->BufStream(buffer->m_pool->m_target, 0, 0)) {
                g_theGxDevicePtr->BufDestroy(buffer);
            }

            vbb->buf = nullptr;
            this->unk_0010.DeleteNode(vbb);
            vbb = next;
        }

        if (this->singlePool && this->pool) {
            g_theGxDevicePtr->PoolDestroy(this->pool);
        }
    }
}

void CMapObjGroup::Destroy() {
    CMapObjGroup::vertexVBList.Destroy();
    CMapObjGroup::indexVBList.Destroy();
}




















bool CMapObjGroup::QueryLiquid(const C3Vector& pos, int32_t* liquidType, float* level) {
    int32_t type = this->liquidType;

    if (!type) {
        return false;
    }

    if (!this->liquidTiles.x || !this->liquidTiles.y) {
        *liquidType = type;
        *level = FLT_MAX;
        return true;
    }

    float fx = (pos.x - this->liquidCorner.x) * OO_COORD_TO_SUBCHUNK;
    float fy = (pos.y - this->liquidCorner.y) * OO_COORD_TO_SUBCHUNK;

    C2iVector tile;
    tile.x = static_cast<int32_t>(floor(fx));
    tile.y = static_cast<int32_t>(floor(fy));

    if (tile.x < 0 || tile.y < 0 || !(tile < this->liquidTiles)) {
        return false;
    }

    if ((this->data->liquid.tiles[tile.y * this->liquidTiles.x + tile.x].flags & BuildingLiquidTile::LIQUID_TYPE_MASK) == BuildingLiquidTile::LIQUID_TYPE_NONE) {
        return false;
    }

    float dx = fx - tile.x;
    float dy = fy - tile.y;
    int32_t v0 = tile.y * this->liquidVerts.x + tile.x;
    int32_t v1 = this->liquidVerts.x + v0;
    float offset = (g_liquidTypeDB.GetRecord(type)->m_flags & LIQUID_TYPE_FLAG_WATER_WALKING) ? 0.01f : 0.0f;

    const BuildingLiquidVertex* verts = this->data->liquid.vertices.data();
    float h0 = verts[v0].height;
    float top = h0 + (verts[v0 + 1].height - h0) * dx;
    float h2 = verts[v1].height;
    float bottom = h2 + (verts[v1 + 1].height - h2) * dx;
    float height = top + (bottom - top) * dy;

    if (offset + height <= pos.z) {
        return false;
    }

    *level = height;
    *liquidType = this->liquidType;
    return true;
}

uint32_t CMapObjGroup::GetNumSharedTiles() {
    if (this->numSharedTiles > 0) {
        return this->numSharedTiles;
    }

    int32_t count = 0;
    const BuildingLiquidTile* tile = this->data->liquid.tiles.data();

    for (int32_t y = 0; y < this->liquidTiles.y; y++) {
        for (int32_t x = 0; x < this->liquidTiles.x; x++) {
            if ((tile->flags & BuildingLiquidTile::LIQUID_TYPE_MASK) != BuildingLiquidTile::LIQUID_TYPE_NONE && (tile->flags & BuildingLiquidTile::SHARED_MASK)) {
                count++;
            }

            tile++;
        }
    }

    this->numSharedTiles = count;
    return count;
}

void VBBList::FreeVBB(VBBList::Block* block) {
    if (!block) {
        return;
    }

    if (this->singlePool) {
        VBBList::Block* prev = block->link.Prev();

        if (prev && prev->clientPtr) {
            prev = nullptr;
        }

        VBBList::Block* next = block->link.Next();

        if (next && next->clientPtr) {
            next = nullptr;
        }

        uint32_t offset = block->offset;
        uint32_t capacity = block->capacity;

        if (prev) {
            offset = prev->offset;
            capacity += prev->capacity;
            prev->link.Unlink();
            this->unk_0010.LinkToTail(prev);
        }

        if (next) {
            capacity += next->capacity;
            next->link.Unlink();
            this->unk_0010.LinkToTail(next);
        }

        block->Set(capacity, 1, offset);
        *block->clientPtr = nullptr;
        block->unused_0008 = 0.0f;
        block->clientPtr = nullptr;
    } else {
        if (block->buf) {
            GxBufDestroy(block->buf);
            block->buf = nullptr;
        }

        if (block->bufPool) {
            g_theGxDevicePtr->PoolDestroy(block->bufPool);
            block->bufPool = nullptr;
        }

        *block->clientPtr = nullptr;
        this->unk_001C.DeleteNode(block);
    }

    if (this->singlePool) {
        uint32_t used = 0;
        uint32_t total = 0;

        for (VBBList::Block* node = this->unk_001C.Head(); node; node = node->link.Next()) {
            used += node->capacity;
            total += node->capacity;
        }
    }
}

void VBBList::AssignBlock(VBBList::Block* block, VBBList::Block** slot, uint32_t itemSize, uint32_t itemCount) {
    STORM_ASSERT(singlePool);

    VBBList::Block* rest = this->AllocBlock();
    this->unk_001C.LinkNode(rest, TSLIST_LINK_AFTER, block);
    rest->Set(1, block->capacity - itemSize * (itemCount + 1), itemSize * (itemCount + 1) + block->offset);
    block->Set(itemSize, itemCount + 1, block->offset);
    block->clientPtr = slot;
    *slot = block;
}

void VBBList::AllocVBB(VBBList::Block** slot, uint32_t itemSize, uint32_t itemCount) {
    if (this->singlePool) {
        STORM_ASSERT(pool);

        uint32_t size = itemSize * (itemCount + 1);

        while (true) {
            VBBList::Block* smallest = nullptr;

            for (VBBList::Block* block = this->unk_001C.Head(); block; block = this->unk_001C.Next(block)) {
                if (block->clientPtr) {
                    if (!smallest || block->capacity < smallest->capacity) {
                        smallest = block;
                    }

                    continue;
                }

                if (size < block->capacity) {
                    this->AssignBlock(block, slot, itemSize, itemCount);
                    return;
                }
            }

            STORM_ASSERT(smallest);

            if (size < smallest->capacity) {
                return;
            }

            this->FreeVBB(smallest);
        }
    }

    VBBList::Block* nbb = this->AllocBlock();
    const char* name = this->target ? "VBBList_idx" : "VBBList_vtx";
    uint32_t size = itemSize * (itemCount + 1);
    nbb->bufPool = g_theGxDevicePtr->PoolCreate(this->target, this->usage, size + 4096, GxPoolHintBit_Unk3, name);
    STORM_ASSERT(nbb->bufPool != NULL);
    nbb->buf = GxBufCreate(nbb->bufPool, itemSize, itemCount, 0);
    STORM_ASSERT(nbb->buf != NULL);
    nbb->offset = 0;
    nbb->capacity = size;
    nbb->clientPtr = slot;
    *slot = nbb;
}

void CMapObjGroup::AllocVB() {
    if (!this->vertsBlock) {
        // The pass of the shadows may be the first to fill the vertices: they are not made again for the colours.
        if (BuildingDraw::TakesStock(*this->parent->root)) {
            this->UseTwoColors();
        }

        uint32_t vertexSize = (this->runtimeFlags & CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT) ? sizeof(CGxVertexPNC2T2) : sizeof(CGxVertexPNCT);
        CMapObjGroup::vertexVBList.AllocVBB(&this->vertsBlock, vertexSize, this->VertexCount());
    }

    if (!CShaderEffect::s_enableShaders && (this->parent->root->flags & BuildingRoot::UNIFIED_RENDER) && !this->data->colors.empty() && this->transBatchCount && !this->transparencyVertsBlock) {
        uint32_t count = this->data->batches[this->transBatchCount - 1].vertexEnd + 1;
        CMapObjGroup::vertexVBList.AllocVBB(&this->transparencyVertsBlock, GxVertexSize(GxVBF_PNCT), count);
    }

    if (!this->indicesBlock) {
        CMapObjGroup::indexVBList.AllocVBB(&this->indicesBlock, sizeof(uint16_t), this->IndexCount());
    }
}

void CMapObjGroup::FreeVB() {
    if (this->vertsBlock) {
        CMapObjGroup::vertexVBList.FreeVBB(this->vertsBlock);
    }

    if (this->layersBlock) {
        CMapObjGroup::vertexVBList.FreeVBB(this->layersBlock);
    }

    if (this->firstColorsBlock) {
        CMapObjGroup::vertexVBList.FreeVBB(this->firstColorsBlock);
    }

    if (this->transparencyVertsBlock) {
        CMapObjGroup::vertexVBList.FreeVBB(this->transparencyVertsBlock);
    }

    if (this->indicesBlock) {
        CMapObjGroup::indexVBList.FreeVBB(this->indicesBlock);
    }

    this->vertsBlock = nullptr;
    this->layersBlock = nullptr;
    this->firstColorsBlock = nullptr;
    this->transparencyVertsBlock = nullptr;
    this->indicesBlock = nullptr;
}

void CMapObjGroup::AllocLiquidVB(EGxVertexBufferFormat format, uint32_t vertexCount, uint32_t indexCount, CGxBatch** batch) {
    if (!this->liquidVertsBlock) {
        CMapObjGroup::vertexVBList.AllocVBB(&this->liquidVertsBlock, GxVertexSize(format), vertexCount);
        this->liquidVertsBlock->buf->m_hasData = 0;
    }

    if (!this->liquidIndicesBlock) {
        CMapObjGroup::indexVBList.AllocVBB(&this->liquidIndicesBlock, 2, indexCount);
        this->liquidIndicesBlock->buf->m_hasData = 0;
    }

    *batch = &this->liquidBatch;
    this->liquidVBRefCount++;
}

void CMapObjGroup::FreeLiquidVB() {
    if (!this->liquidVBRefCount) {
        return;
    }

    if (--this->liquidVBRefCount) {
        return;
    }

    if (this->liquidVertsBlock) {
        CMapObjGroup::vertexVBList.FreeVBB(this->liquidVertsBlock);
    }

    if (this->liquidIndicesBlock) {
        CMapObjGroup::indexVBList.FreeVBB(this->liquidIndicesBlock);
    }

    this->liquidVertsBlock = nullptr;
    this->liquidIndicesBlock = nullptr;
}

void CMapObjGroup::Clear() {
    this->CancelLoad();
    this->levels.clear();

    this->aaBsp.Clear();
    this->FreeVB();

    this->groupName = nullptr;
    this->portalStart = 0;
    this->portalCount = 0;
    this->data = std::make_unique<BuildingGroup>();
    this->lampColors.clear();
    this->doorColors.clear();

    CMapObjOccluder* occluder = this->m_occluderList.Head();

    while (occluder) {
        CMapObjOccluder* next = occluder->m_link.Next();
        CMapObj::FreeOccluder(occluder);
        occluder = next;
    }

    this->runtimeFlags &= ~CMapObjGroup::RUNTIME_FLAGS::LOADED;
}

CMapObjGroup::~CMapObjGroup() {
    this->Clear();
}

int32_t CMapObjGroup::GetLiquidType(uint32_t groupLiquid) const {
    if (groupLiquid < NUM_BASIC_LIQUID_TYPES && groupLiquid) {
        switch ((groupLiquid - 1) & 3) {
            case LIQUID_BASIC_TYPE_WATER:
                return (this->flags & BuildingGroup::F_USE_ALTERNATE_LIQUID_TYPE) ? LIQUID_TYPE_WMO_OCEAN : LIQUID_TYPE_WMO_WATER;

            case LIQUID_BASIC_TYPE_OCEAN:
                return LIQUID_TYPE_WMO_OCEAN;

            case LIQUID_BASIC_TYPE_MAGMA:
                return LIQUID_TYPE_WMO_MAGMA;

            case LIQUID_BASIC_TYPE_SLIME:
                return LIQUID_TYPE_WMO_SLIME;
        }
    }

    return groupLiquid;
}

// Name from the 12213 assertions; rounds the way the liquid tile walk does (inferred).
static inline int32_t Fast_ftol(float f) {
    return CMath::fint_(f - 0.5f);
}

void CMapObjGroup::VectorIntersectLiquidSX(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles) {
    int32_t tileX = Fast_ftol(startPoint.x);
    int32_t tileY = Fast_ftol(startPoint.y);

    STORM_ASSERT(Fast_ftol(endPoint.y)==tileY);

    int32_t edgeX = Fast_ftol(endPoint.x);
    int32_t step = edgeX >= tileX ? 1 : -1;
    edgeX += step;

    while (tileX != edgeX) {
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = tileX;
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = tileY;
        tileX += step;
    }
}

void CMapObjGroup::VectorIntersectLiquidSY(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles) {
    int32_t tileX = Fast_ftol(startPoint.x);
    int32_t tileY = Fast_ftol(startPoint.y);

    STORM_ASSERT(Fast_ftol(endPoint.x)==tileX);

    int32_t edgeY = Fast_ftol(endPoint.y);
    int32_t step = edgeY >= tileY ? 1 : -1;
    edgeY += step;

    while (tileY != edgeY) {
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = tileX;
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = tileY;
        tileY += step;
    }
}

void CMapObjGroup::VectorIntersectLiquidDX(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles) {
    int32_t tileX = Fast_ftol(startPoint.x);
    int32_t tileY = Fast_ftol(startPoint.y);
    int32_t step;
    float frac;

    if (startPoint.x > endPoint.x) {
        step = -1;
        frac = static_cast<float>(tileX + 1) - startPoint.x;
    } else {
        step = 1;
        frac = startPoint.x - static_cast<float>(tileX);
    }

    float slope = (endPoint.y - startPoint.y) / fabs(endPoint.x - startPoint.x);
    float startY = startPoint.y - frac * slope;
    float offset = 0.0f;
    int32_t edgeX = Fast_ftol(endPoint.x) + step;
    int32_t prevY = tileY;

    if (tileX != edgeX) {
        do {
            if (tileY != prevY) {
                STORM_ASSERT(numTiles<maxTiles);
                tiles[numTiles++] = tileX;
                STORM_ASSERT(numTiles<maxTiles);
                tiles[numTiles++] = prevY;
            }

            offset += slope;
            STORM_ASSERT(numTiles<maxTiles);
            tiles[numTiles++] = tileX;
            STORM_ASSERT(numTiles<maxTiles);
            tiles[numTiles++] = tileY;
            tileX += step;
            prevY = tileY;
            tileY = Fast_ftol(offset + startY);
        } while (tileX != edgeX);
    }

    if (tileY != prevY && tileY >= 0 && tileY < this->liquidTiles.y) {
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = edgeX - step;
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = tileY;
    }

    STORM_ASSERT(edgeX-step == Fast_ftol(endPoint.x));
    STORM_ASSERT(prevY == Fast_ftol(endPoint.y) || tileY == Fast_ftol(endPoint.y));
}

void CMapObjGroup::VectorIntersectLiquidDY(const C3Vector& startPoint, const C3Vector& endPoint, uint32_t& numTiles, uint8_t* tiles, uint32_t maxTiles) {
    int32_t tileX = Fast_ftol(startPoint.x);
    int32_t tileY = Fast_ftol(startPoint.y);
    int32_t step;
    float frac;

    if (startPoint.y > endPoint.y) {
        step = -1;
        frac = static_cast<float>(tileY + 1) - startPoint.y;
    } else {
        step = 1;
        frac = startPoint.y - static_cast<float>(tileY);
    }

    float slope = (endPoint.x - startPoint.x) / fabs(endPoint.y - startPoint.y);
    float startX = startPoint.x - frac * slope;
    float offset = 0.0f;
    int32_t edgeY = Fast_ftol(endPoint.y) + step;
    int32_t prevX = tileX;

    if (tileY != edgeY) {
        do {
            if (tileX != prevX) {
                STORM_ASSERT(numTiles<maxTiles);
                tiles[numTiles++] = prevX;
                STORM_ASSERT(numTiles<maxTiles);
                tiles[numTiles++] = tileY;
            }

            offset += slope;
            STORM_ASSERT(numTiles<maxTiles);
            tiles[numTiles++] = tileX;
            STORM_ASSERT(numTiles<maxTiles);
            tiles[numTiles++] = tileY;
            tileY += step;
            prevX = tileX;
            tileX = Fast_ftol(offset + startX);
        } while (tileY != edgeY);
    }

    if (tileX != prevX && tileX >= 0 && tileX < this->liquidTiles.x) {
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = tileX;
        STORM_ASSERT(numTiles<maxTiles);
        tiles[numTiles++] = edgeY - step;
    }

    STORM_ASSERT(prevX == Fast_ftol(endPoint.x) || tileX == Fast_ftol(endPoint.x));
    STORM_ASSERT(edgeY-step == Fast_ftol(endPoint.y));
}

bool CMapObjGroup::VectorIntersectLiquidTiles(const C3Segment& seg, float* t, uint32_t flags, uint32_t* tileCount, uint8_t* tiles, World::TriData* triData, CMapObjDef* mapObjDef) {
    int32_t type = this->liquidType;

    if (!type || !this->liquidTiles.x || !this->liquidTiles.y) {
        return false;
    }

    if ((flags & WORLD_QUERY_WATER_WALK_LIQUID) && !(flags & WORLD_QUERY_LIQUID) && !(g_liquidTypeDB.GetRecord(type)->m_flags & LIQUID_TYPE_FLAG_WATER_WALKING)) {
        return false;
    }

    float dx = seg.end.x - seg.start.x;
    float dy = seg.end.y - seg.start.y;
    float dz = seg.end.z - seg.start.z;
    float invLength = 1.0f / CMath::sqrt_(dx * dx + dz * dz + dy * dy);

    C3Ray ray;
    ray.origin = seg.start;
    ray.dir.x = dx * invLength;
    ray.dir.y = dy * invLength;
    ray.dir.z = invLength * dz;

    const C3Vector* verts = this->data->liquid.positions.data();
    uint32_t tris[2][3];
    tris[0][0] = 0;
    tris[0][1] = this->liquidVerts.x + 1;
    tris[0][2] = this->liquidVerts.x;
    tris[1][0] = 0;
    tris[1][1] = 1;
    tris[1][2] = this->liquidVerts.x + 1;

    World::TriData::Batch* batch = nullptr;
    uint16_t* indices = nullptr;
    bool found = false;

    for (uint32_t i = 0; i < *tileCount; i += 2) {
        uint32_t tileX = tiles[0];
        uint32_t tileY = tiles[1];

        STORM_ASSERT(tileX>=0 && tileX<liquidTiles.x && tileY>=0 && tileY<liquidTiles.y);

        if ((this->data->liquid.tiles[tileY * this->liquidTiles.x + tileX].flags & BuildingLiquidTile::LIQUID_TYPE_MASK) != BuildingLiquidTile::LIQUID_TYPE_NONE) {
            uint32_t base = tileX + tileY * this->liquidVerts.x;

            for (uint32_t j = 0; j < 2; j++) {
                uint32_t triIndices[3];
                triIndices[0] = base + tris[j][0];
                triIndices[1] = base + tris[j][1];
                triIndices[2] = base + tris[j][2];

                float hitT = 1.0f;

                if (!NTempest::Intersect(ray, verts, triIndices, &hitT, nullptr, 0.01f)) {
                    continue;
                }

                hitT *= invLength;

                if (hitT >= *t || hitT < 0.0f) {
                    continue;
                }

                *t = hitT;

                if (!triData) {
                    found = true;
                    continue;
                }

                if (!found) {
                    batch = triData->AllocBatch();

                    if (batch) {
                        batch->def = mapObjDef;
                        batch->matrix = &mapObjDef->mat;
                        batch->vertices = this->data->liquid.positions.data();
                        indices = triData->AllocIndices(3);
                        batch->vertexIndices = indices;
                    }
                }

                found = true;

                if (!batch || !batch->vertexIndices) {
                    continue;
                }

                batch->indexCount = 0;

                for (uint32_t k = 0; k < 3; k++) {
                    uint16_t index = base + tris[j][k];
                    indices[batch->indexCount++] = index;
                    batch->minVertexIndex = batch->minVertexIndex < index ? batch->minVertexIndex : index;
                    batch->maxVertexIndex = batch->maxVertexIndex > index ? batch->maxVertexIndex : index;
                }

                batch->faceCount++;
            }
        }

        tiles += 2;
    }

    return found;
}

bool CMapObjGroup::VectorIntersectLiquid(const C3Segment& seg, float* t, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef) {
    float sizeY = this->liquidTiles.y * SMOLTILE_SIZE - 0.1f;
    sizeY = sizeY > 0.0f ? sizeY : 0.0f;
    float sizeX = SMOLTILE_SIZE * this->liquidTiles.x - 0.1f;
    sizeX = sizeX > 0.0f ? sizeX : 0.0f;

    CAaBox box;
    box.b.x = this->liquidCorner.x;
    box.b.y = this->liquidCorner.y;
    box.b.z = this->liquidHeight;
    box.t.x = sizeX + this->liquidCorner.x;
    box.t.y = sizeY + this->liquidCorner.y;
    box.t.z = this->liquidMaxHeight;

    C3Vector startPoint = seg.start;
    C3Vector endPoint = seg.end;
    C3Vector dir;
    dir.x = endPoint.x - startPoint.x;
    dir.y = endPoint.y - startPoint.y;
    dir.z = endPoint.z - startPoint.z;

    float lengthSq = dir.z * dir.z + dir.y * dir.y + dir.x * dir.x;

    if (lengthSq > 2.3841858e-7f) {
        float invLength = 1.0f / CMath::sqrt_(lengthSq);
        dir.x *= invLength;
        dir.y *= invLength;
        dir.z *= invLength;
    }

    if (!box.ContainsPoint(startPoint)) {
        C3Ray ray;
        ray.origin = seg.start;
        ray.dir = dir;
        float rayT = 1.0f;

        if (!NTempest::Intersect(ray, box, &rayT, &startPoint)) {
            return false;
        }
    }

    if (!box.ContainsPoint(endPoint)) {
        C3Ray ray;
        ray.origin = endPoint;
        dir.x = -dir.x;
        dir.y = -dir.y;
        dir.z = -dir.z;
        ray.dir = dir;
        float rayT = 1.0f;

        if (!NTempest::Intersect(ray, box, &rayT, &endPoint)) {
            return false;
        }
    }

    uint32_t tileCount = 0;
    uint8_t tiles[0x800];

    startPoint.x = (startPoint.x - this->liquidCorner.x) * OO_COORD_TO_SUBCHUNK;
    startPoint.y = (startPoint.y - this->liquidCorner.y) * OO_COORD_TO_SUBCHUNK;
    startPoint.z = startPoint.z * OO_COORD_TO_SUBCHUNK;

    STORM_ASSERT(startPoint.x>=0.f && startPoint.x<liquidTiles.x && startPoint.y>=0.f && startPoint.y<liquidTiles.y);

    endPoint.x = (endPoint.x - this->liquidCorner.x) * OO_COORD_TO_SUBCHUNK;
    endPoint.y = (endPoint.y - this->liquidCorner.y) * OO_COORD_TO_SUBCHUNK;
    endPoint.z = OO_COORD_TO_SUBCHUNK * endPoint.z;

    STORM_ASSERT(endPoint.x>=0.f && endPoint.x<liquidTiles.x && endPoint.y>=0.f && endPoint.y<liquidTiles.y);

    float deltaX = endPoint.x - startPoint.x;
    float deltaY = fabs(endPoint.y - startPoint.y);

    STORM_ASSERT(liquidTiles.x<256 && liquidTiles.y<256);

    if (deltaY < 2.3841858e-7f) {
        this->VectorIntersectLiquidSX(startPoint, endPoint, tileCount, tiles, sizeof(tiles));
    } else if (fabs(deltaX) < 2.3841858e-7f) {
        this->VectorIntersectLiquidSY(startPoint, endPoint, tileCount, tiles, sizeof(tiles));
    } else if (deltaY >= fabs(deltaX)) {
        this->VectorIntersectLiquidDY(startPoint, endPoint, tileCount, tiles, sizeof(tiles));
    } else {
        this->VectorIntersectLiquidDX(startPoint, endPoint, tileCount, tiles, sizeof(tiles));
    }

    return this->VectorIntersectLiquidTiles(seg, t, flags, &tileCount, tiles, triData, mapObjDef);
}

bool CMapObjGroup::GetLiquidTris(const CAaBox& box, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef) {
    int32_t type = this->liquidType;

    if (!type || !this->liquidTiles.x || !this->liquidTiles.y) {
        return false;
    }

    if ((flags & WORLD_QUERY_WATER_WALK_LIQUID) && !(flags & WORLD_QUERY_LIQUID) && !(g_liquidTypeDB.GetRecord(type)->m_flags & LIQUID_TYPE_FLAG_WATER_WALKING)) {
        return false;
    }

    C3Vector points[2];
    points[0].x = box.b.x - this->liquidCorner.x;
    points[0].y = box.b.y - this->liquidCorner.y;
    points[0].z = box.b.z;
    points[1].x = box.t.x - this->liquidCorner.x;
    points[1].y = box.t.y - this->liquidCorner.y;
    points[1].z = box.t.z;

    CAaBox bounds = CAaBox::Bounding(points, 2);

    CiRect rect;
    rect.maxX = static_cast<int32_t>(floor(bounds.t.x * OO_COORD_TO_SUBCHUNK));
    rect.maxY = static_cast<int32_t>(floor(bounds.t.y * OO_COORD_TO_SUBCHUNK));
    rect.minY = static_cast<int32_t>(floor(bounds.b.y * OO_COORD_TO_SUBCHUNK));
    rect.minX = static_cast<int32_t>(floor(bounds.b.x * OO_COORD_TO_SUBCHUNK));

    if (rect.maxX < 0 || rect.maxY < 0 || rect.minX >= this->liquidTiles.x || rect.minY >= this->liquidTiles.y) {
        return false;
    }

    CiRect clip;
    clip.minY = 0;
    clip.minX = 0;
    clip.maxY = this->liquidTiles.y - 1;
    clip.maxX = this->liquidTiles.x - 1;
    rect &= clip;

    int32_t vertSkip = this->liquidVerts.x - rect.maxX + rect.minX - 2;
    int32_t height = rect.maxY - rect.minY;
    int32_t width = rect.maxX - rect.minX;
    uint32_t cullSize = (width + 2) * (height + 2);
    int32_t first = rect.minX + rect.minY * this->liquidVerts.x;

    if (cullSize > CMapObjGroup::LIQUID_CULL_VERTEX_LIMIT) {
        return false;
    }

    uint8_t* cull = static_cast<uint8_t*>(alloca(cullSize));
    const C3Vector* vert = this->data->liquid.positions.data() + first;
    uint8_t* cullOut = cull;

    for (int32_t y = rect.minY; y <= rect.maxY + 1; y++) {
        for (int32_t x = rect.minX; x <= rect.maxX + 1; x++) {
            *cullOut++ = CullLiquidVertexZ(box, *vert);
            vert++;
        }

        vert += vertSkip;
    }

    const C3Vector* tileVert = this->data->liquid.positions.data() + first;
    const BuildingLiquidTile* tile = &this->data->liquid.tiles[rect.minY * this->liquidTiles.x + rect.minX];
    int32_t tileSkip = this->liquidTiles.x - rect.maxX + rect.minX - 1;

    int32_t cullTris[2][3];
    cullTris[0][0] = 0;
    cullTris[0][1] = width + 3;
    cullTris[0][2] = width + 2;
    cullTris[1][0] = 0;
    cullTris[1][1] = 1;
    cullTris[1][2] = width + 3;

    int32_t vertTris[2][3];
    vertTris[0][0] = 0;
    vertTris[0][1] = this->liquidVerts.x + 1;
    vertTris[0][2] = this->liquidVerts.x;
    vertTris[1][0] = 0;
    vertTris[1][1] = 1;
    vertTris[1][2] = this->liquidVerts.x + 1;

    World::TriData::Batch* batch = nullptr;
    uint16_t* indices = nullptr;
    bool found = false;
    const uint8_t* cullTile = cull;

    for (int32_t y = rect.minY; y <= rect.maxY; y++) {
        for (int32_t x = rect.minX; x <= rect.maxX; x++) {
            if ((tile->flags & BuildingLiquidTile::LIQUID_TYPE_MASK) != BuildingLiquidTile::LIQUID_TYPE_NONE) {
                for (uint32_t j = 0; j < 2; j++) {
                    if (cullTile[cullTris[j][0]] & cullTile[cullTris[j][2]] & cullTile[cullTris[j][1]]) {
                        continue;
                    }

                    if (!found) {
                        batch = triData->AllocBatch();

                        if (batch) {
                            batch->def = mapObjDef;
                            batch->matrix = &mapObjDef->mat;
                            batch->vertices = this->data->liquid.positions.data();
                            indices = triData->AllocIndices(6 * (width + 1) * (height + 1));
                            batch->vertexIndices = indices;
                        }
                    }

                    found = true;

                    if (!batch || !batch->vertexIndices) {
                        continue;
                    }

                    for (uint32_t k = 0; k < 3; k++) {
                        uint16_t index = (tileVert - this->data->liquid.positions.data()) + vertTris[j][k];
                        indices[batch->indexCount++] = index;
                        batch->minVertexIndex = batch->minVertexIndex < index ? batch->minVertexIndex : index;
                        batch->maxVertexIndex = batch->maxVertexIndex > index ? batch->maxVertexIndex : index;
                    }

                    batch->faceCount++;
                }
            }

            tileVert++;
            tile++;
            cullTile++;
        }

        tileVert += tileSkip + 1;
        tile += tileSkip;
        cullTile++;
    }

    return found;
}

bool CMapObjGroup::GetLiquidTris(const CFrustum& frustum, uint32_t flags, World::TriData* triData, CMapObjDef* mapObjDef) {
    int32_t type = this->liquidType;

    if (!type || !this->liquidTiles.x || !this->liquidTiles.y) {
        return false;
    }

    if ((flags & WORLD_QUERY_WATER_WALK_LIQUID) && !(flags & WORLD_QUERY_LIQUID) && !(g_liquidTypeDB.GetRecord(type)->m_flags & LIQUID_TYPE_FLAG_WATER_WALKING)) {
        return false;
    }

    C3Vector offset;
    offset.x = -this->liquidCorner.x;
    offset.y = -this->liquidCorner.y;
    offset.z = -this->liquidCorner.z;

    CWFrustum localFrustum;
    static_cast<CFrustum&>(localFrustum) = frustum;
    localFrustum.Translate(offset);

    CAaBox bounds = CAaBox::Bounding(localFrustum.corners, 8);

    CiRect rect;
    rect.maxX = static_cast<int32_t>(floor(bounds.t.x * OO_COORD_TO_SUBCHUNK));
    rect.maxY = static_cast<int32_t>(floor(bounds.t.y * OO_COORD_TO_SUBCHUNK));
    rect.minY = static_cast<int32_t>(floor(bounds.b.y * OO_COORD_TO_SUBCHUNK));
    rect.minX = static_cast<int32_t>(floor(bounds.b.x * OO_COORD_TO_SUBCHUNK));

    if (rect.maxX < 0 || rect.maxY < 0 || rect.minX >= this->liquidTiles.x || rect.minY >= this->liquidTiles.y) {
        return false;
    }

    CiRect clip;
    clip.minY = 0;
    clip.minX = 0;
    clip.maxY = this->liquidTiles.y - 1;
    clip.maxX = this->liquidTiles.x - 1;
    rect &= clip;

    int32_t vertSkip = this->liquidVerts.x - rect.maxX + rect.minX - 2;
    int32_t height = rect.maxY - rect.minY;
    int32_t width = rect.maxX - rect.minX;
    uint32_t cullSize = (width + 2) * (height + 2);
    int32_t first = rect.minX + rect.minY * this->liquidVerts.x;

    if (cullSize > CMapObjGroup::LIQUID_CULL_VERTEX_LIMIT) {
        return false;
    }

    uint8_t* cull = static_cast<uint8_t*>(alloca(cullSize));
    const C3Vector* vert = this->data->liquid.positions.data() + first;
    uint8_t* cullOut = cull;

    for (int32_t y = rect.minY; y <= rect.maxY + 1; y++) {
        for (int32_t x = rect.minX; x <= rect.maxX + 1; x++) {
            frustum.Cull(*vert, *cullOut);
            vert++;
            cullOut++;
        }

        vert += vertSkip;
    }

    const C3Vector* tileVert = this->data->liquid.positions.data() + first;
    const BuildingLiquidTile* tile = &this->data->liquid.tiles[rect.minY * this->liquidTiles.x + rect.minX];
    int32_t tileSkip = this->liquidTiles.x - rect.maxX + rect.minX - 1;

    int32_t cullTris[2][3];
    cullTris[0][0] = 0;
    cullTris[0][1] = width + 3;
    cullTris[0][2] = width + 2;
    cullTris[1][0] = 0;
    cullTris[1][1] = 1;
    cullTris[1][2] = width + 3;

    int32_t vertTris[2][3];
    vertTris[0][0] = 0;
    vertTris[0][1] = this->liquidVerts.x + 1;
    vertTris[0][2] = this->liquidVerts.x;
    vertTris[1][0] = 0;
    vertTris[1][1] = 1;
    vertTris[1][2] = this->liquidVerts.x + 1;

    World::TriData::Batch* batch = nullptr;
    uint16_t* indices = nullptr;
    bool found = false;
    const uint8_t* cullTile = cull;

    for (int32_t y = rect.minY; y <= rect.maxY; y++) {
        for (int32_t x = rect.minX; x <= rect.maxX; x++) {
            if ((tile->flags & BuildingLiquidTile::LIQUID_TYPE_MASK) != BuildingLiquidTile::LIQUID_TYPE_NONE) {
                for (uint32_t j = 0; j < 2; j++) {
                    if (cullTile[cullTris[j][0]] & cullTile[cullTris[j][2]] & cullTile[cullTris[j][1]]) {
                        continue;
                    }

                    if (!found) {
                        batch = triData->AllocBatch();

                        if (batch) {
                            batch->def = mapObjDef;
                            batch->matrix = &mapObjDef->mat;
                            batch->vertices = this->data->liquid.positions.data();
                            indices = triData->AllocIndices(6 * (width + 1) * (height + 1));
                            batch->vertexIndices = indices;
                        }
                    }

                    found = true;

                    if (!batch || !batch->vertexIndices) {
                        continue;
                    }

                    for (uint32_t k = 0; k < 3; k++) {
                        uint16_t index = (tileVert - this->data->liquid.positions.data()) + vertTris[j][k];
                        indices[batch->indexCount++] = index;
                        batch->minVertexIndex = batch->minVertexIndex < index ? batch->minVertexIndex : index;
                        batch->maxVertexIndex = batch->maxVertexIndex > index ? batch->maxVertexIndex : index;
                    }

                    batch->faceCount++;
                }
            }

            tileVert++;
            tile++;
            cullTile++;
        }

        tileVert += tileSkip + 1;
        tile += tileSkip;
        cullTile++;
    }

    return found;
}

bool CMapObjGroup::GetLiquidFacets(const CAaBox& box, uint32_t flags, World::FacetData* facets, CMapObjDef* mapObjDef) {
    World::TriData::ResetPools();

    World::TriData triData;
    this->GetLiquidTris(box, flags, &triData, mapObjDef);

    WOWGUID guid = mapObjDef->objectGuid;
    World::TriDataToFacetData(&triData, facets, guid);

    return World::TriData::nBatches != 0;
}

static bool TriangleOutsideAaBox(const CAaBox* box, const C3Vector* v0, const C3Vector* v1, const C3Vector* v2) {
    const float* b = &box->b.x;
    const float* t = &box->t.x;
    const float* p0 = &v0->x;
    const float* p1 = &v1->x;
    const float* p2 = &v2->x;

    for (uint32_t axis = 0; axis < 3; axis++) {
        if ((t[axis] - p0[axis] < 0.0f && t[axis] - p1[axis] < 0.0f && t[axis] - p2[axis] < 0.0f) || (p0[axis] - b[axis] < 0.0f && p1[axis] - b[axis] < 0.0f && p2[axis] - b[axis] < 0.0f)) {
            return true;
        }
    }

    return false;
}

template <>
void BspQuery_Volume<CAaBox>::operator()(uint32_t face) {
    if (this->m_faceIgnoreFlags & (this->m_group->faces.flags[face] & 0xFF)) {
        return;
    }

    BspQuery::testFaces.push_back(face);
    this->m_group->faces.flags[face] |= BuildingFace::F_COLLIDE_HIT;
    const BuildingGroup& group = *this->m_group;

    if (!TriangleOutsideAaBox(this->m_volume, &group.positions[group.faces.Corner(3 * face)], &group.positions[group.faces.Corner(3 * face + 1)], &group.positions[group.faces.Corner(3 * face + 2)])) {
        BspQuery::hitFaces.push_back(face);
    }
}

template <>
bool BspQuery_Volume<CAaBox>::GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node) {
    if (!g_BspDigestCache) {
        return false;
    }

    CAaBspNodeDigest* digest = g_BspDigestCache->GetDigest(aaBsp, node, *this->m_group);

    if (!digest) {
        return false;
    }

    const CAaBox* box = this->m_volume;
    float x0 = box->b.x;
    float y0 = box->b.y;
    float z0 = box->b.z;
    float x1 = box->t.x;
    float y1 = box->t.y;
    float z1 = box->t.z;

    STORM_ASSERT(x0 <= x1);
    STORM_ASSERT(y0 <= y1);
    STORM_ASSERT(z0 <= z1);

    uint8_t outcodes[452];

    for (uint32_t i = 0; i < digest->m_nVertices; i++) {
        const C3Vector& vertex = digest->m_vertices[i];
        uint8_t code = 0;

        if (x0 >= vertex.x) {
            code = 0x20;
        }

        if (x1 <= vertex.x) {
            code |= 0x10;
        }

        if (y0 >= vertex.y) {
            code |= 0x8;
        }

        if (y1 <= vertex.y) {
            code |= 0x4;
        }

        if (z0 >= vertex.z) {
            code |= 0x2;
        }

        if (z1 <= vertex.z) {
            code |= 0x1;
        }

        outcodes[i] = code;
    }

    for (uint32_t i = 0; i < digest->m_nFaces; i++) {
        uint16_t ignore = this->m_faceIgnoreFlags;
        uint32_t face = digest->m_faceIndices[i];

        if (ignore & digest->m_faceFlags[i]) {
            continue;
        }

        if (ignore & (this->m_group->faces.flags[face] & 0xFF)) {
            continue;
        }

        BspQuery::testFaces.push_back(face);
        this->m_group->faces.flags[face] |= BuildingFace::F_COLLIDE_HIT;
        const uint16_t* verts = &digest->m_faceVertexIndices[3 * i];

        if (!(outcodes[verts[0]] & outcodes[verts[1]] & outcodes[verts[2]] & 0x3F)) {
            BspQuery::hitFaces.push_back(face);
        }
    }

    return true;
}

bool CMapObjGroup::GetTris(const CAaBox& box, uint32_t flags, uint16_t faceIgnoreFlags, World::TriData* triData, CMapObjDef* mapObjDef) {
    uint32_t batchCount = World::TriData::nBatches;
    int32_t overflow = WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_NONE;
    BspQuery_Volume<CAaBox> query;
    query.m_overflowFlags = &overflow;
    query.m_group = this->data.get();
    query.m_volume = &box;
    query.m_faceIgnoreFlags = faceIgnoreFlags | BuildingFace::F_COLLIDE_HIT;
    CAaBsp_Query_AaBox<BspQuery_Volume<CAaBox>> bspQuery;
    bspQuery.m_aaBsp = &this->aaBsp;
    bspQuery.m_f = &query;
    bspQuery.GetFaceIndices(0, box, this->aaBsp.aaBox);
    this->GetTrisFromQuery(triData, query, mapObjDef, overflow);

    if (flags & WORLD_QUERY_LIQUID_MASK) {
        this->GetLiquidTris(box, flags, triData, mapObjDef);
    }

    return World::TriData::nBatches != batchCount;
}

bool CMapObjGroup::Intersect(C3Segment& seg, float* dist, uint32_t flags, uint16_t faceIgnoreFlags, int32_t* hitIndex) {
    bool hit = false;
    BspQuery_Segment query(*this->data, seg, dist, faceIgnoreFlags, this->parent->root->materials.data());
    CAaBsp_Query_Segment<BspQuery_Segment> bspQuery;
    bspQuery.m_aaBsp = &this->aaBsp;
    bspQuery.m_f = &query;
    bspQuery.GetFaceIndices(0, seg, this->aaBsp.aaBox);

    if (!BspQuery::hitFaces.empty()) {
        *hitIndex = BspQuery::hitFaces[0];
        hit = true;
    }

    if ((flags & WORLD_QUERY_LIQUID_MASK) && (this->flags & BuildingGroup::F_HAS_LIQUID) && this->VectorIntersectLiquid(seg, dist, flags, nullptr, nullptr)) {
        *hitIndex = 0;
        hit = true;
    }

    return hit;
}

bool CMapObjGroup::GetFacesForLinking(C3Segment& seg, float* t0, int32_t* face0, float* t1, int32_t* face1) {
    BspQuery_SegmentLink query(*this->data, seg, *t0, *t1);
    CAaBsp_Query_Segment<BspQuery_SegmentLink> bspQuery;
    bspQuery.m_aaBsp = &this->aaBsp;
    bspQuery.m_f = &query;
    bspQuery.GetFaceIndices(0, seg, this->aaBsp.aaBox);
    return query.GetHits(t0, face0, t1, face1);
}

/**
 * The light on what stands in a room of a newer building: that of its floor, by the rule of the walls. The files leave the ambient
 * colour and the lamps out of the colours of the vertices.
 *
 * @param floor  the colour of the floor under it; its alpha, the share of the light of outside, is kept
 * @param point  in the space of the building
 */
static CImVector LightInRoom(const BuildingRoot& root, const BuildingGroup& group, uint32_t doodadSet, CImVector floor, const C3Vector& point) {
    const CImVector ambient = BuildingAmbient(root, group, doodadSet);
    const C3Vector light(static_cast<float>(ambient.r + 2 * floor.r) * ONE_OVER_255, static_cast<float>(ambient.g + 2 * floor.g) * ONE_OVER_255,
        static_cast<float>(ambient.b + 2 * floor.b) * ONE_OVER_255);
    const C3Vector lit = WithLamps(light, BuildingLightAt(root, group, point, C3Vector(0.0f, 0.0f, 1.0f)));
    const auto toByte = [](float value) { return static_cast<uint8_t>(std::min(value, 1.0f) * 255.0f + 0.5f); };

    floor.r = toByte(lit.x);
    floor.g = toByte(lit.y);
    floor.b = toByte(lit.z);
    return floor;
}

bool CMapObjGroup::QueryLighting(const C3Vector& point, uint32_t face, uint32_t doodadSet, CImVector* color, uint8_t* flag) {
    const BuildingRoot& root = *this->parent->root;
    const bool known = face < this->data->faces.Count();

    // A newer group may have no colours. Its walls are drawn as black ones then, with all of the light of outside between the two.
    if (root.filesByNumber && (!known || this->data->colors.empty())) {
        CImVector floor;
        floor.a = known && this->data->transBatchCount ? 0xFF : 0;
        *color = LightInRoom(root, *this->data, doodadSet, floor, point);
        *flag = known ? this->data->faces.flags[face] & BuildingFace::F_TRANSITION : 0;
        return true;
    }

    if (!known) {
        *color = root.ambientColor;
        *flag = 0;
        return true;
    }

    static uint32_t s_axisPairs[3][2] = { { 1, 2 }, { 2, 0 }, { 0, 1 } };

    const uint32_t indices[3] = { this->data->faces.Corner(3 * face), this->data->faces.Corner(3 * face + 1), this->data->faces.Corner(3 * face + 2) };
    const C3Vector& p0 = this->data->positions[indices[0]];
    const C3Vector& p1 = this->data->positions[indices[1]];
    const C3Vector& p2 = this->data->positions[indices[2]];
    float ax = p2.x - p0.x;
    float ay = p2.y - p0.y;
    float az = p2.z - p0.z;
    float bx = p1.x - p0.x;
    float by = p1.y - p0.y;
    float bz = p1.z - p0.z;
    C3Vector normal = C3Vector(by * az - bz * ay, bz * ax - az * bx, ay * bx - ax * by);
    uint32_t axis = normal.MajorAxis();
    uint32_t i = s_axisPairs[axis][0];
    uint32_t j = s_axisPairs[axis][1];

    const float* v0 = &p0.x;
    const float* v1 = &p1.x;
    const float* v2 = &p2.x;
    const float* pt = &point.x;
    float e1i = v1[i] - v0[i];
    float e2i = v2[i] - v0[i];
    float di = pt[i] - v0[i];
    float e1j = v1[j] - v0[j];
    float e2j = v2[j] - v0[j];
    float inv = 1.0f / (e2j * e1i - e1j * e2i);
    float dj = pt[j] - v0[j];
    float u = (e2j * di - e2i * dj) * inv;
    float w = inv * (e1i * dj - di * e1j);

    int32_t weight1 = static_cast<int32_t>(u * 256.0f);
    int32_t weight2 = static_cast<int32_t>(w * 256.0f);
    int32_t weight0 = 256 - weight2 - weight1;

    if (weight1 < 0) {
        int32_t d = weight2 * weight1 / (weight2 + weight0);
        weight0 += weight1 - d;
        weight2 += d;
        weight1 = 0;
    }

    if (weight2 < 0) {
        int32_t d = weight2 * weight1 / (weight0 + weight1);
        weight1 += d;
        weight0 += weight2 - d;
        weight2 = 0;
    }

    if (weight0 < 0) {
        int32_t d = weight0 * weight1 / (weight2 + weight1);
        weight2 += weight0 - d;
        weight1 += d;
        weight0 = 0;
    }

    CImVector* colors = this->data->colors.data();
    color->a = static_cast<uint8_t>((weight1 * colors[indices[1]].a + weight0 * colors[indices[0]].a + weight2 * colors[indices[2]].a) >> 8);
    color->r = static_cast<uint8_t>((weight0 * colors[indices[0]].r + weight1 * colors[indices[1]].r + weight2 * colors[indices[2]].r) >> 8);
    color->g = static_cast<uint8_t>((weight1 * colors[indices[1]].g + weight0 * colors[indices[0]].g + weight2 * colors[indices[2]].g) >> 8);
    color->b = static_cast<uint8_t>((weight1 * colors[indices[1]].b + weight0 * colors[indices[0]].b + weight2 * colors[indices[2]].b) >> 8);

    *flag = this->data->faces.flags[face] & BuildingFace::F_TRANSITION;

    if (root.filesByNumber) {
        *color = LightInRoom(root, *this->data, doodadSet, *color, point);
        return true;
    }

    uint32_t r = 2 * color->r;
    uint32_t g = 2 * color->g;
    uint32_t b = 2 * color->b;

    if (root.flags & BuildingRoot::UNIFIED_RENDER) {
        r += root.ambientColor.r;
        g += root.ambientColor.g;
        b += root.ambientColor.b;
    }

    color->r = r >= 0xFF ? 0xFF : static_cast<uint8_t>(r);
    color->g = g >= 0xFF ? 0xFF : static_cast<uint8_t>(g);
    color->b = b >= 0xFF ? 0xFF : static_cast<uint8_t>(b);
    return true;
}

template <>
bool BspQuery_Volume<CWFrustum>::GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node) {
    return false;
}

static bool QueryCull(const CWFrustum* frustum, const C3Vector* v0, const C3Vector* v1, const C3Vector* v2) {
    uint8_t outside0;
    uint8_t outside1;
    uint8_t outside2;
    frustum->Cull(*v0, outside0);
    frustum->Cull(*v1, outside1);
    frustum->Cull(*v2, outside2);
    return (outside1 & outside2 & outside0) != 0;
}

template <>
void BspQuery_Volume<CWFrustum>::operator()(uint32_t face) {
    if (this->m_faceIgnoreFlags & (this->m_group->faces.flags[face] & 0xFF)) {
        return;
    }

    BspQuery::testFaces.push_back(face);
    this->m_group->faces.flags[face] |= BuildingFace::F_COLLIDE_HIT;
    const BuildingGroup& group = *this->m_group;

    if (!QueryCull(this->m_volume, &group.positions[group.faces.Corner(3 * face)], &group.positions[group.faces.Corner(3 * face + 1)], &group.positions[group.faces.Corner(3 * face + 2)])) {
        BspQuery::hitFaces.push_back(face);
    }
}

bool CMapObjGroup::GetTris(const CWFrustum& frustum, uint32_t flags, uint16_t faceIgnoreFlags, World::TriData* triData, CMapObjDef* mapObjDef) {
    uint32_t batchCount = World::TriData::nBatches;

    if (flags & WORLD_QUERY_WMO_MASK) {
        int32_t overflow = WORLD_TRI_QUERY_STATUS::TRI_QUERY_STATUS_NONE;
        BspQuery_Volume<CWFrustum> query;
        query.m_overflowFlags = &overflow;
        query.m_group = this->data.get();
        query.m_volume = &frustum;
        query.m_faceIgnoreFlags = faceIgnoreFlags | BuildingFace::F_COLLIDE_HIT;
        CAaBox box = CAaBox::Bounding(frustum.corners, 8);
        CAaBsp_Query_AaBox<BspQuery_Volume<CWFrustum>> bspQuery;
        bspQuery.m_aaBsp = &this->aaBsp;
        bspQuery.m_f = &query;
        bspQuery.GetFaceIndices(0, box, this->aaBsp.aaBox);
        this->GetTrisFromQuery(triData, query, mapObjDef, overflow);
    }

    if (flags & WORLD_QUERY_LIQUID_MASK) {
        this->GetLiquidTris(frustum, flags, triData, mapObjDef);
    }

    return World::TriData::nBatches != batchCount;
}

int32_t CMapObjGroup::FaceCount() const {
    return static_cast<int32_t>(this->data->faces.Count());
}

C2Vector CMapObjGroup::TexCoord(uint32_t vertex) const {
    return this->data->texCoords[0].empty() ? C2Vector(0.0f, 0.0f) : this->data->texCoords[0][vertex];
}

int32_t CMapObjGroup::IndexCount() const {
    return static_cast<int32_t>(this->data->faces.CornerCount());
}

int32_t CMapObjGroup::VertexCount() const {
    return static_cast<int32_t>(this->data->positions.size());
}

int32_t CMapObjGroup::BatchCount() const {
    return static_cast<int32_t>(this->data->batches.size());
}

int32_t CMapObjGroup::LightRefCount() const {
    return static_cast<int32_t>(this->data->lights.size());
}

int32_t CMapObjGroup::DoodadRefCount() const {
    return static_cast<int32_t>(this->data->doodads.size());
}

/** Writes the corners of the faces into a buffer of the device made for IndexCount() numbers of 16 bits. */
void CMapObjGroup::CopyIndices(void* buffer) const {
    const BuildingFaces& faces = this->data->faces;
    faces.CopyCorners16({ static_cast<uint16_t*>(buffer), faces.CornerCount() });
}
