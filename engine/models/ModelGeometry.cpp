#include "engine/models/ModelGeometry.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/data/ModelData.h"

// See ModelGeometry.h.

// The vertices go to the card as they are.
static_assert(sizeof(ModelVertex) == 48 && offsetof(ModelVertex, weights) == 12 && offsetof(ModelVertex, bones) == 16 && offsetof(ModelVertex, normal) == 20 && offsetof(ModelVertex, texCoords) == 32, "GxVBF_PBNT2");

ModelGeometryStore::~ModelGeometryStore() {
    this->m_vertexBuffer.Destroy();
    this->m_indexBuffer.Destroy();
}

std::span<ModelVertex> ModelGeometryStore::MakeVertices(uint32_t count) {
    this->m_vertices.resize(count);
    return this->m_vertices;
}

std::span<uint16_t> ModelGeometryStore::MakeIndices(uint32_t count) {
    this->m_indices.resize(count);
    return this->m_indices;
}

void ModelGeometryStore::Take(const ModelSkin&, const ModelSkinGeometry&) {
    // The reader wrote into the memory it was given. The device is not of this thread: the buffers wait for Finish.
}

void ModelGeometryStore::Drop() {
    this->m_vertices = {};
    this->m_indices = {};
}

void ModelGeometryStore::Finish() {
    this->FillBuffers();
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
        GxBufDestroy(this->buffer);
        g_theGxDevicePtr->PoolDestroy(this->pool);
        this->buffer = nullptr;
        this->pool = nullptr;
    }
}

std::unique_ptr<ModelGeometryStore> MakeModelGeometry(const char* fileName) {
    return std::make_unique<ModelGeometryStore>(fileName);
}
