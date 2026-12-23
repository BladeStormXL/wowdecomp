#ifndef ENGINE_SOURCE_MODEL2_M2PARTICLEBATCHES_H
#define ENGINE_SOURCE_MODEL2_M2PARTICLEBATCHES_H

#include <cstdint>

class CM2Scene;
struct CGxBuf;
struct M2Element;

/**
 * The vertices of all the batches of particles of a pass, written before the pass is drawn.
 *
 * The original writes the vertices of a batch when it comes to it. Here each batch of the pass first takes its own piece
 * of the stream of vertices, in the order of the pass, and the threads of Jobs then fill the pieces straight in the memory
 * of the GPU. The draws stay where they were, with the same vertices in the same order.
 *
 * Only for the main thread. A batch that is not here is written by CM2SceneRender::DrawBatchedParticle, as in the original.
 */
namespace CM2ParticleBatches {
    struct Batch {
        uint32_t index; // Of its first element in the pass.
        uint32_t firstEmitter;
        uint32_t emitterCount;
        CGxBuf* buf;
        // Up to the last particle that shows; a hidden one before it leaves triangles of no size.
        uint32_t vertices;
    };

    /**
     * Writes the vertices of a pass. Forgets those of the pass before.
     *
     * @return the number of the pass, for Find
     */
    uint32_t Write(CM2Scene* scene, M2Element* elements, const uint32_t* indices, uint32_t count);

    /**
     * Gives the batch that starts at an element of a pass, or nullptr when it has none whose memory still stands. The
     * batches are asked for in the order of the pass.
     */
    const Batch* Find(uint32_t pass, uint32_t index);

    /** Gives the buffers back to the device. */
    void Destroy();
}

#endif
