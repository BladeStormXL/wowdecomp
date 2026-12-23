#pragma once

#include <cstdint>
#include <span>
#include "engine/models/Types.h"

class CM2Scene;
struct CGxBuf;
class CGxTex;
struct M2Element;

/**
 * The vertices of all the batches of particles of a pass, written before the pass is drawn.
 *
 * The original writes the vertices of a batch when it comes to it. Here each batch of the pass first takes its own piece
 * of the stream of vertices, in the order of the pass, and the threads of Jobs then fill the pieces straight in the memory
 * of the GPU. The draws stay where they were, with the same vertices in the same order.
 *
 * With CM2Cache::CACHE_GPU_PARTICLES the threads write the particles themselves instead (ParticleRecords), and a program makes
 * their quads. A batch with an emitter this cannot show has its vertices written as before, at the same place of the pass.
 *
 * Only for the main thread. A batch that is not here is written by CM2SceneRender::DrawBatchedParticle, as in the original.
 */
namespace CM2ParticleBatches {
    struct Batch {
        uint32_t index; // Of its first element in the pass.
        uint32_t firstEmitter;
        uint32_t emitterCount;
        // Null for a batch whose quads a program makes: Draw shows it.
        CGxBuf* buf;
        // Of a batch without a buffer, and how it repeated when its records were written.
        CGxTex* texture;
        uint32_t wraps;
        // Up to the last particle that shows; a hidden one before it leaves triangles of no size.
        uint32_t vertices;
        // Something it needs found no memory: it is as if it was not here.
        bool refused;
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

    /**
     * Draws a batch without a buffer, and in the same draw those that follow it in the pass without anything between them, as
     * long as one pipeline can show them. It leaves the states of the client's own draws as they are.
     *
     * @return the batches it drew, which follow each other in memory too; none when the card refuses the pipeline
     */
    std::span<const Batch> Draw(const Batch& batch, M2PASS pass);

    /** Gives the buffers back to the device. */
    void Destroy();
}
