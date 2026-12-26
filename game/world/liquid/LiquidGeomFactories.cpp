#include "game/world/buildings/BuildingData.h"
#include "game/world/liquid/LiquidGeomFactories.h"
#include "engine/memory/CDataAllocator.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/storm/storm.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/liquid/MapChunkLiquid.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjGroup.h"

namespace Liquid {
static CDataAllocator s_meshGeomFactoryAllocator(sizeof(Liquid::CMeshGeomFactory), 4);

static CDataAllocator s_chunkGeomFactoryAllocator(sizeof(Liquid::CChunkGeomFactory), 0x10);
}

void Liquid::CMeshGeomFactory::SetMagma(int32_t magma) {
    this->m_magma = magma;
}

void Liquid::CMeshGeomFactory::SetTexCoord1ValueX(float value) {
    this->m_texCoord1ValueX = value;
}

void Liquid::CMeshGeomFactory::SetDiffuseColor(const CImVector& color) {
    this->m_diffuseColor = color;
}

void Liquid::ClearGeomFactories() {
    Liquid::s_meshGeomFactoryAllocator.Clear(".?AVCMeshGeomFactory@Liquid@@", SLOG_OBJECT, 1);
    Liquid::s_chunkGeomFactoryAllocator.Clear(".?AVCChunkGeomFactory@Liquid@@", SLOG_OBJECT, 1);
}

void Liquid::CMeshGeomFactory::Purge() {
    if (this->m_mapObjGroup) {
        this->m_mapObjGroup->FreeLiquidVB();
    }
}

void Liquid::CChunkGeomFactory::Purge() {
    if (this->m_buf) {
        CMapChunkLiquidBuf::Free(this->m_buf);
        this->m_buf = nullptr;
    }
}

void Liquid::CMeshGeomFactory::Release() {
    STORM_ASSERT(m_refs);

    if (this->m_refs-- == 1) {
        this->~CMeshGeomFactory();
        Liquid::s_meshGeomFactoryAllocator.PutData(this, nullptr, 0);
    }
}

void Liquid::CChunkGeomFactory::Release() {
    STORM_ASSERT(m_refs);

    if (this->m_refs-- == 1) {
        this->~CChunkGeomFactory();
        Liquid::s_chunkGeomFactoryAllocator.PutData(this, nullptr, 0);
    }
}

bool Liquid::CChunkGeomFactory::SetTransform(C44Matrix* transform) {
    if (this->m_transform == *transform) {
        return true;
    }

    this->m_transform = *transform;
    this->m_dirty = 1;

    return true;
}

void Liquid::CMeshGeomFactory::GetBuffers(EGxVertexBufferFormat vtxFormat, CGxBuf** vtxBuffer, CGxBuf** idxBuffer, CGxBatch* batch) {
    if (static_cast<uint16_t>(this->m_mapObjGroup->liquidMaterialId) >= static_cast<uint32_t>(this->m_mapObj->MaterialCount())) {
        SErrDisplayAppFatal("Water in chunk \"%s\" of object \"%s\" has no materialId.", this->m_mapObjGroup->groupName, this->m_mapObj->wmoName);
    }

    uint32_t sharedCols = this->m_sharedVerts[0].m_count;
    uint32_t sharedRows = this->m_sharedVerts[1].m_count;
    uint32_t sharedTiles = this->m_mapObjGroup->GetNumSharedTiles();
    uint32_t vtxBufferSize = (sharedRows + this->m_mapObjGroup->liquidVerts.y) * (sharedCols + this->m_mapObjGroup->liquidVerts.x) + 6 * sharedTiles;
    STORM_ASSERT(vtxBufferSize < 65536);
    STORM_ASSERT(vtxBufferSize * 3 < 131072);
    this->m_mapObjGroup->AllocLiquidVB(vtxFormat, vtxBufferSize, 3 * vtxBufferSize, &this->m_batch);

    *vtxBuffer = this->m_mapObjGroup->liquidVertsBlock->buf;
    *idxBuffer = this->m_mapObjGroup->liquidIndicesBlock->buf;
    STORM_ASSERT(*vtxBuffer && *idxBuffer);

    if (!(*vtxBuffer)->m_hasData || !(*vtxBuffer)->m_valid || !(*idxBuffer)->m_hasData || !(*idxBuffer)->m_valid) {
        char* vtxStream = g_theGxDevicePtr->BufLock(*vtxBuffer);
        STORM_ASSERT(vtxStream);
        uint16_t* idxStream = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(*idxBuffer));
        STORM_ASSERT(idxStream);
        uint16_t* indexStart = idxStream;

        if (!vtxStream || !idxStream) {
            if (vtxStream) {
                CGxBuf* buf = *vtxBuffer;
                g_theGxDevicePtr->BufUnlock(buf, 0);
                buf->m_hasData = 1;
            }

            if (idxStream) {
                CGxBuf* buf = *idxBuffer;
                g_theGxDevicePtr->BufUnlock(buf, 0);
                buf->m_hasData = 1;
            }

            return;
        }

        uint32_t stride = GxVertexSize(vtxFormat);
        C3Vector* position = reinterpret_cast<C3Vector*>(vtxStream + GxVertexAttribOffset(vtxFormat, GxVA_Position));
        C3Vector* normal = nullptr;
        CImVector* color = nullptr;
        C2Vector* texCoord0 = nullptr;
        C2Vector* texCoord1 = nullptr;

        if (GxVertexHasAttrib(vtxFormat, GxVA_Normal)) {
            normal = reinterpret_cast<C3Vector*>(vtxStream + GxVertexAttribOffset(vtxFormat, GxVA_Normal));
        }

        if (GxVertexHasAttrib(vtxFormat, GxVA_Color0)) {
            color = reinterpret_cast<CImVector*>(vtxStream + GxVertexAttribOffset(vtxFormat, GxVA_Color0));
        }

        if (GxVertexHasAttrib(vtxFormat, GxVA_TexCoord0)) {
            texCoord0 = reinterpret_cast<C2Vector*>(vtxStream + GxVertexAttribOffset(vtxFormat, GxVA_TexCoord0));
        }

        if (GxVertexHasAttrib(vtxFormat, GxVA_TexCoord1)) {
            texCoord1 = reinterpret_cast<C2Vector*>(vtxStream + GxVertexAttribOffset(vtxFormat, GxVA_TexCoord1));
        }

        const CImVector* liquidColor = &this->m_diffuseColor;
        uint16_t vtxCnt = this->m_mapObj->BuildLiquidVerts(this->m_mapObjGroup, C44Matrix(), liquidColor, this->m_magma, this->m_texCoord1ValueX, this->m_sharedVerts, stride, &position, &normal, &color, &texCoord0, &texCoord1);
        this->m_mapObj->BuildLiquidIndices(this->m_mapObjGroup, this->m_sharedVerts, &idxStream, 0);
        vtxCnt += this->m_mapObj->ClipGroupGeometry(this->m_mapObjGroup, C44Matrix(), liquidColor, this->m_magma, this->m_texCoord1ValueX, stride, &position, &normal, &color, &texCoord0, &texCoord1, &idxStream, vtxCnt);
        STORM_ASSERT(vtxCnt <= vtxBufferSize);

        CGxBuf* buf = *vtxBuffer;
        g_theGxDevicePtr->BufUnlock(buf, 0);
        buf->m_hasData = 1;

        if (idxStream) {
            buf = *idxBuffer;
            g_theGxDevicePtr->BufUnlock(buf, 0);
            buf->m_hasData = 1;
        }

        CGxBatch* meshBatch = this->m_batch;
        meshBatch->m_primType = GxPrim_TriangleStrip;
        meshBatch->m_start = 0;
        meshBatch->m_count = idxStream - indexStart;
        meshBatch->m_minIndex = 0;
        meshBatch->m_maxIndex = vtxCnt - 1;
    }

    *batch = *this->m_batch;
}

void Liquid::CMeshGeomFactory::GetSurface(std::vector<MeshCorner>& corners, std::vector<uint16_t>& strip) const {
    const uint32_t most = (this->m_sharedVerts[1].m_count + this->m_mapObjGroup->liquidVerts.y) * (this->m_sharedVerts[0].m_count + this->m_mapObjGroup->liquidVerts.x) + 6 * this->m_mapObjGroup->GetNumSharedTiles();
    corners.assign(most, {});
    strip.assign(3 * static_cast<size_t>(most), 0);

    if (!most) {
        return;
    }

    constexpr uint32_t STRIDE = sizeof(MeshCorner);
    C3Vector* position = &corners[0].place;
    C3Vector* normal = nullptr;
    CImVector* color = nullptr;
    C2Vector* texCoord0 = nullptr;
    C2Vector* texCoord1 = &corners[0].depth;
    uint16_t* index = strip.data();
    uint32_t count = this->m_mapObj->BuildLiquidVerts(this->m_mapObjGroup, C44Matrix(), &this->m_diffuseColor, this->m_magma, this->m_texCoord1ValueX, this->m_sharedVerts, STRIDE, &position, &normal, &color, &texCoord0, &texCoord1);
    this->m_mapObj->BuildLiquidIndices(this->m_mapObjGroup, this->m_sharedVerts, &index, 0);
    count += this->m_mapObj->ClipGroupGeometry(this->m_mapObjGroup, C44Matrix(), &this->m_diffuseColor, this->m_magma, this->m_texCoord1ValueX, STRIDE, &position, &normal, &color, &texCoord0, &texCoord1, &index, static_cast<uint16_t>(count));
    corners.resize(count);
    strip.resize(static_cast<size_t>(index - strip.data()));
}

Liquid::CMeshGeomFactory::~CMeshGeomFactory() {
    this->Liquid::CMeshGeomFactory::Purge();
}

Liquid::CChunkGeomFactory::CChunkGeomFactory() {
    this->m_refs = 1;
    this->m_dirty = 1;
    this->m_buf = nullptr;
    this->m_batch.m_primType = GxPrims_Last;
    this->m_batch.m_start = 0;
    this->m_batch.m_count = 0;
    this->m_batch.m_minIndex = 0;
    this->m_batch.m_maxIndex = 0;
}

Liquid::CChunkGeomFactory::~CChunkGeomFactory() {
    this->Liquid::CChunkGeomFactory::Purge();
}

Liquid::CMeshGeomFactory::CMeshGeomFactory() {
    this->m_refs = 1;
    this->m_mapObj = nullptr;
    this->m_mapObjGroup = nullptr;
    this->m_batch = nullptr;
    *reinterpret_cast<int32_t*>(&this->m_diffuseColor) = -1;
    this->m_texCoord1ValueX = 0.0f;
    this->m_magma = 0;
    this->unused_0024 = 0;
}

Liquid::CMeshGeomFactory* Liquid::CMeshGeomFactory::Create(CMapObj* mapObj, CMapObjGroup* mapObjGroup) {
    Liquid::CMeshGeomFactory* factory = Liquid::s_meshGeomFactoryAllocator.New<Liquid::CMeshGeomFactory>(0);
    factory->m_mapObj = mapObj;
    factory->m_mapObjGroup = mapObjGroup;

    return factory;
}

Liquid::CChunkGeomFactory* Liquid::CChunkGeomFactory::Create(const TSGrowableArray<CChunkLiquid*>& chunks) {
    void* mem = Liquid::s_chunkGeomFactoryAllocator.GetData(0, ".?AVCChunkGeomFactory@Liquid@@", SLOG_OBJECT);
    Liquid::CChunkGeomFactory* factory = mem ? new (mem) Liquid::CChunkGeomFactory() : nullptr;

    for (uint32_t i = 0; i < chunks.m_count; i++) {
        factory->m_chunks.New(chunks.m_data[i]);
    }

    return factory;
}

void Liquid::CChunkGeomFactory::GetBuffers(EGxVertexBufferFormat vtxFormat, CGxBuf** vertexBuf, CGxBuf** indexBuf, CGxBatch* batch) {
    if (this->m_buf && this->m_buf->Valid() && !this->m_dirty) {
        STORM_ASSERT(m_vtxFormat == vtxFormat);
        *vertexBuf = this->m_buf->GetVertexBuffer();
        *indexBuf = this->m_buf->GetIndexBuffer();
        *batch = this->m_batch;
        return;
    }

    static TSGrowableArray<uint16_t> s_vertexCounts;

    s_vertexCounts.Clear();

    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;

    for (uint32_t i = 0; i < this->m_chunks.m_count; i++) {
        CChunkLiquid* liquid = this->m_chunks.m_data[i];
        uint16_t cols = liquid->tileEnd.y - liquid->tileBegin.y;
        uint16_t rows = liquid->tileEnd.x - liquid->tileBegin.x;
        uint16_t count = (cols + 1) * (rows + 1);
        s_vertexCounts.New(count);
        vertexCount += count;
        indexCount += 6 * cols * rows;
    }

    if (!this->m_buf) {
        this->m_buf = CMapChunkLiquidBuf::Alloc(vertexCount, indexCount, CMapChunkLiquidBuf::FLAGS::NONE, vtxFormat);
    }

    *vertexBuf = this->m_buf->GetVertexBuffer();
    *indexBuf = this->m_buf->GetIndexBuffer();

    if (this->m_dirty) {
        (*vertexBuf)->m_hasData = 0;
        (*indexBuf)->m_hasData = 0;
    }

    CGxBuf* vb = *vertexBuf;

    if (!vb->m_hasData || !vb->m_valid) {
        char* data = g_theGxDevicePtr->BufLock(vb);

        if (data) {
            uint32_t stride = GxVertexSize(vtxFormat);
            C3Vector* position = reinterpret_cast<C3Vector*>(data + GxVertexAttribOffset(vtxFormat, GxVA_Position));
            C3Vector* normal = nullptr;
            uint32_t* color = nullptr;
            C2Vector* texCoord0 = nullptr;
            C2Vector* texCoord1 = nullptr;

            if (GxVertexHasAttrib(vtxFormat, GxVA_Normal)) {
                normal = reinterpret_cast<C3Vector*>(data + GxVertexAttribOffset(vtxFormat, GxVA_Normal));
            }

            if (GxVertexHasAttrib(vtxFormat, GxVA_Color0)) {
                color = reinterpret_cast<uint32_t*>(data + GxVertexAttribOffset(vtxFormat, GxVA_Color0));
            }

            if (GxVertexHasAttrib(vtxFormat, GxVA_TexCoord0)) {
                texCoord0 = reinterpret_cast<C2Vector*>(data + GxVertexAttribOffset(vtxFormat, GxVA_TexCoord0));
            }

            if (GxVertexHasAttrib(vtxFormat, GxVA_TexCoord1)) {
                texCoord1 = reinterpret_cast<C2Vector*>(data + GxVertexAttribOffset(vtxFormat, GxVA_TexCoord1));
            }

            CChunkLiquid* first = this->m_chunks.m_data[0];

            for (uint32_t i = 0; i < this->m_chunks.m_count; i++) {
                CChunkLiquid* liquid = this->m_chunks.m_data[i];
                C44Matrix transform = this->m_transform;
                C3Vector offset(liquid->topLeftCoords.x - first->topLeftCoords.x, liquid->topLeftCoords.y - first->topLeftCoords.y, liquid->topLeftCoords.z - first->topLeftCoords.z);
                transform.Translate(offset);
                liquid->BuildVertices(&transform, stride, &position, &normal, &color, &texCoord1, &texCoord0);
            }

            g_theGxDevicePtr->BufUnlock(vb, 0);
            vb->m_hasData = 1;
        }
    }

    CGxBuf* ib = *indexBuf;

    if (!ib->m_hasData || !ib->m_valid) {
        batch->m_primType = GxPrim_TriangleStrip;
        batch->m_start = 0;
        batch->m_count = 0;
        batch->m_minIndex = 0;
        batch->m_maxIndex = vertexCount - 1;

        uint16_t* indices = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(ib));
        uint16_t baseVertex = 0;

        for (uint32_t i = 0; i < this->m_chunks.m_count; i++) {
            this->m_chunks.m_data[i]->BuildIndices(indices + batch->m_count, baseVertex, batch);
            baseVertex += s_vertexCounts.m_data[i];
        }

        g_theGxDevicePtr->BufUnlock(ib, 0);
        ib->m_hasData = 1;
        this->m_batch = *batch;
    }

    this->m_vtxFormat = vtxFormat;
    this->m_dirty = 0;
}

bool Liquid::CMeshGeomFactory::SetTransform(C44Matrix* transform) {
    return false;
}
