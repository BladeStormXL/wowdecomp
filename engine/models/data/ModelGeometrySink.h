#pragma once

#include <cstdint>
#include <span>
#include "engine/models/data/ModelData.h"

/** The vertices, the indices and the sections of a skin, as they go to the graphics card. */
struct ModelSkinGeometry {
    /// In the order of the skin. Each names its bones by their number in the model.
    std::span<const ModelVertex> vertices;
    /// Section after section; each is a number of `vertices`.
    std::span<const uint16_t> indices;
    std::span<const ModelSection> sections;
};

/**
 * Who receives the geometry of a skin. The reader asks for the memory, writes into it, and calls Take once, at the
 * end of the read and from its thread, while the bytes of the files are still there. Nothing is called for a skin
 * that is refused after the memory was asked for but Drop.
 */
class ModelGeometrySink {
    public:
    virtual ~ModelGeometrySink() = default;
    /// Memory for the vertices and for the indices: a buffer to send to the card, or the sink's own.
    virtual std::span<ModelVertex> MakeVertices(uint32_t count) = 0;
    virtual std::span<uint16_t> MakeIndices(uint32_t count) = 0;
    virtual void Take(const ModelSkin& skin, const ModelSkinGeometry& geometry) = 0;
    /// The skin was refused: what was made is not used.
    virtual void Drop() = 0;
};
