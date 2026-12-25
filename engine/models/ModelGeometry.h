#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "engine/graphics/device/Types.h"
#include "engine/models/data/ModelGeometrySink.h"

struct CGxBuf;
struct CGxPool;

/**
 * The geometry of a file of models: it receives the vertices and the indices while the skin is read, keeps them in
 * memory, and gives them to the graphics card for as long as the file is drawn.
 *
 * In the order of its life:
 * - MakeModelGeometry, then MakeVertices, MakeIndices and Take, on the thread that reads the file, which may not be the
 *   main one. One thread at a time has the object, and nothing else reads it meanwhile. Other files are read at the
 *   same time on other threads, each into an object of its own.
 * - Finish, once, on the main thread, and only after Take.
 * - From then on CM2Shared::GetGeometry gives it out. The vertices and the indices do not change any more: any thread
 *   may read them without a lock.
 * - FillBuffers before each draw and ReleaseBuffers once the file is no longer drawn, on the main thread, as often as it takes.
 * - Its end, always on the main thread, also when the file was refused (Drop) or let go before it was read whole: Take
 *   and Finish may then never have been called.
 */
class ModelGeometryStore final : public ModelGeometrySink {
    public:
    explicit ModelGeometryStore(const char* fileName) : m_name(fileName) {}
    ~ModelGeometryStore() override;
    ModelGeometryStore(const ModelGeometryStore&) = delete;
    ModelGeometryStore& operator=(const ModelGeometryStore&) = delete;

    /// Both give nothing for more than a buffer of the card may hold: the reader then refuses the skin.
    std::span<ModelVertex> MakeVertices(uint32_t count) override;
    std::span<uint16_t> MakeIndices(uint32_t count) override;
    void Take(const ModelSkin& skin, const ModelSkinGeometry& geometry) override;
    void Drop() override;

    /**
     * Does what only the main thread may do for the card. Called just before the state of the file becomes Ready, from
     * the callback of a read or from a wait for the file, so possibly in the middle of a frame, but never inside a loop
     * of Jobs.
     *
     * It has nothing to do: the first draw makes the buffers, so that a file nobody sees takes no memory of the card.
     */
    void Finish();

    /**
     * Makes the buffers of the card, or fills them again when the card lost their bytes. For who draws, before each draw: it costs nothing
     * when they are whole. On the main thread, outside of the loops of Jobs.
     *
     * @return    false without memory on the card, and for a skin without a triangle: nothing can be drawn then
     */
    bool FillBuffers();

    /**
     * Gives the memory of the card back, for a file that is not drawn for some time: what CM2Shared::DestroyBuffers does to its own. The
     * vertices and the indices stay in memory, and FillBuffers makes the buffers again. On the main thread; the draws already asked for
     * keep what they read.
     */
    void ReleaseBuffers();

    /// Vertices, as GxVBF_PBNT2 has them, and Indices. Null before FillBuffers and after ReleaseBuffers.
    CGxBuf* VertexBuffer() const {
        return this->m_vertexBuffer.buffer;
    }

    CGxBuf* IndexBuffer() const {
        return this->m_indexBuffer.buffer;
    }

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
    /// A buffer alone in its pool, both from FillBuffers to ReleaseBuffers.
    struct Buffer {
        CGxPool* pool = nullptr;
        CGxBuf* buffer = nullptr;

        bool Fill(EGxPoolTarget target, std::span<const std::byte> bytes, uint32_t itemSize, const std::string& name);
        void Destroy();
    };

    /// The pools keep a pointer to it.
    const std::string m_name;
    std::vector<ModelVertex> m_vertices;
    std::vector<uint16_t> m_indices;
    Buffer m_vertexBuffer;
    Buffer m_indexBuffer;
};

/**
 * Makes the object that receives the geometry of a file. Called on the thread that reads the file, by several threads at
 * the same time for several files.
 *
 * @param fileName    the name of the file of the model, for the names of the buffers; valid during the call only
 * @return            never null
 */
std::unique_ptr<ModelGeometryStore> MakeModelGeometry(const char* fileName);
