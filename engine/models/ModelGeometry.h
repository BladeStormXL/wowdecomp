#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>
#include "engine/models/data/ModelGeometrySink.h"

/**
 * The geometry of a file of models: it receives the vertices and the indices while the skin is read, keeps them in
 * memory, and gives them to the graphics card.
 *
 * In the order of its life:
 * - MakeModelGeometry, then MakeVertices, MakeIndices and Take, on the thread that reads the file, which may not be the
 *   main one. One thread at a time has the object, and nothing else reads it meanwhile. Other files are read at the
 *   same time on other threads, each into an object of its own.
 * - Finish, once, on the main thread, and only after Take.
 * - From then on CM2Shared::GetGeometry gives it out. The vertices and the indices do not change any more: any thread
 *   may read them without a lock.
 * - Its end, always on the main thread, also when the file was refused (Drop) or let go before it was read whole: Take
 *   and Finish may then never have been called.
 */
class ModelGeometryStore final : public ModelGeometrySink {
    public:
    std::span<ModelVertex> MakeVertices(uint32_t count) override;
    std::span<uint16_t> MakeIndices(uint32_t count) override;
    void Take(const ModelSkin& skin, const ModelSkinGeometry& geometry) override;
    void Drop() override;

    /**
     * Does what only the main thread may do for the card. Called just before the state of the file becomes Ready, from
     * the callback of a read or from a wait for the file, so possibly in the middle of a frame, but never inside a loop
     * of Jobs.
     *
     * It has no failure to tell: without memory on the card the file is Ready all the same, and the first draw asks for
     * the buffers again.
     */
    void Finish();

    /**
     * What Take received, for as long as the object lives: a buffer that lost its bytes is filled from here, and the
     * hits on the triangles and the models drawn as one are made from here. Of no use before Take.
     */
    std::span<const ModelVertex> Vertices() const {
        return this->m_vertices;
    }

    /// Section after section, as ModelSection::firstIndex counts them; each is a place in Vertices.
    std::span<const uint16_t> Indices() const {
        return this->m_indices;
    }

    private:
    std::vector<ModelVertex> m_vertices;
    std::vector<uint16_t> m_indices;
};

/**
 * Makes the object that receives the geometry of a file. Called on the thread that reads the file, by several threads at
 * the same time for several files.
 *
 * @param fileName    the name of the file of the model, for the names of the buffers; valid during the call only
 * @return            never null
 */
std::unique_ptr<ModelGeometryStore> MakeModelGeometry(const char* fileName);
