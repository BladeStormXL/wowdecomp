#include "engine/models/ModelGeometry.h"

// See ModelGeometry.h. The geometry is in plain memory: the buffers of the card are still made by CM2Shared.

std::span<ModelVertex> ModelGeometryStore::MakeVertices(uint32_t count) {
    this->m_vertices.resize(count);
    return this->m_vertices;
}

std::span<uint16_t> ModelGeometryStore::MakeIndices(uint32_t count) {
    this->m_indices.resize(count);
    return this->m_indices;
}

void ModelGeometryStore::Take(const ModelSkin&, const ModelSkinGeometry&) {
    // The reader wrote into the memory it was given: there is nothing to copy.
}

void ModelGeometryStore::Drop() {
    this->m_vertices = {};
    this->m_indices = {};
}

void ModelGeometryStore::Finish() {}

std::unique_ptr<ModelGeometryStore> MakeModelGeometry(const char*) {
    return std::make_unique<ModelGeometryStore>();
}
