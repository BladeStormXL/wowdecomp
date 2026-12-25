#include "engine/models/ModelGeometry.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/data/ModelData.h"

// See ModelGeometry.h.

// The vertices go to the card as they are.
static_assert(sizeof(ModelVertex) == 48 && offsetof(ModelVertex, weights) == 12 && offsetof(ModelVertex, bones) == 16 && offsetof(ModelVertex, normal) == 20 && offsetof(ModelVertex, texCoords) == 32, "GxVBF_PBNT2");

/// What GxBufCreate takes at most. The indices of 16 bits name less than a tenth of it in vertices.
static constexpr size_t MAX_BUFFER_BYTES = 32 * 1024 * 1024;

ModelGeometryStore::~ModelGeometryStore() {
    this->ReleaseBuffers();
}

std::span<ModelVertex> ModelGeometryStore::MakeVertices(uint32_t count) {
    if (count > MAX_BUFFER_BYTES / sizeof(ModelVertex)) {
        return {};
    }

    this->m_vertices.resize(count);
    return this->m_vertices;
}

std::span<uint16_t> ModelGeometryStore::MakeIndices(uint32_t count) {
    if (count > MAX_BUFFER_BYTES / sizeof(uint16_t)) {
        return {};
    }

    this->m_indices.resize(count);
    return this->m_indices;
}

void ModelGeometryStore::Take(const ModelSkin&, const ModelSkinGeometry&) {
    // The reader wrote into the memory it was given. The buffers wait for the first draw.
}

void ModelGeometryStore::Drop() {
    this->m_vertices = {};
    this->m_indices = {};
}

void ModelGeometryStore::Finish() {}

void ModelGeometryStore::ReleaseBuffers() {
    this->m_vertexBuffer.Destroy();
    this->m_indexBuffer.Destroy();
}

bool ModelGeometryStore::FillBuffers() {
    JOBS_ASSERT_SERIAL();

    if (this->m_vertices.empty() || this->m_indices.empty()) {
        return false;
    }

    const bool vertices = this->m_vertexBuffer.Fill(GxPoolTarget_Vertex, std::as_bytes(std::span(this->m_vertices)), sizeof(ModelVertex), this->m_name);
    const bool indices = this->m_indexBuffer.Fill(GxPoolTarget_Index, std::as_bytes(std::span(this->m_indices)), sizeof(uint16_t), this->m_name);
    return vertices && indices;
}

bool ModelGeometryStore::Buffer::Fill(EGxPoolTarget target, std::span<const std::byte> bytes, uint32_t itemSize, const std::string& name) {
    if (!this->buffer) {
        this->pool = g_theGxDevicePtr->PoolCreate(target, GxPoolUsage_Static, static_cast<int32_t>(bytes.size()), GxPoolHintBit_Unk1, name.c_str());
        this->buffer = GxBufCreate(this->pool, itemSize, static_cast<uint32_t>(bytes.size() / itemSize), 0);
    }

    if (!GxBufValid(this->buffer)) {
        GxBufData(this->buffer, bytes.data(), static_cast<uint32_t>(bytes.size()), 0);
    }

    return GxBufValid(this->buffer);
}

void ModelGeometryStore::Buffer::Destroy() {
    if (this->buffer) {
        JOBS_ASSERT_SERIAL();
        GxBufDestroy(this->buffer);
        g_theGxDevicePtr->PoolDestroy(this->pool);
        this->buffer = nullptr;
        this->pool = nullptr;
    }
}

std::unique_ptr<ModelGeometryStore> MakeModelGeometry(const char* fileName) {
    return std::make_unique<ModelGeometryStore>(fileName);
}
