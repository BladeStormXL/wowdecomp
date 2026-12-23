#include <cstdint>
#include <cstring>
#include "Engine/Source/Base/Jobs.h"
#include "Engine/Source/Base/Profile.h"
#include "Engine/Source/Gx/Buffer.h"
#include "Engine/Source/Gx/CGxBuf.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/CGxPool.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/CM2SceneRender.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2ParticleBatches.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Services/ParticleSystem2.h"
#include "Engine/Source/Services/Texture.h"
#include "Engine/Source/Storm/H/stpl.h"
#include "Engine/Source/Tempest/C3Vector.h"
#include "Engine/Source/Tempest/C44Matrix.h"

namespace {
    // Emitters of one block of the loop: some microseconds of vertices.
    const uint32_t EMITTER_BLOCK = 4;

    struct Emitter {
        CParticleEmitter2* emitter;
        const C44Matrix* frameOfReference;
        uint8_t* data;
        uint32_t size;
        uint32_t firstRecord;
        uint32_t first; // Whether it is the first of its batch.
        uint32_t written; // Bytes.
    };

    TSGrowableArray<CM2ParticleBatches::Batch> s_batches;
    TSGrowableArray<Emitter> s_emitters;
    /// Room for the emitters that sort their particles.
    TSGrowableArray<CSortableParticleRecord> s_records;
    /// One for each batch of a pass, kept from one pass to the next.
    TSGrowableArray<CGxBuf*> s_bufs;
    uint32_t s_pass;
    /// The first batch that Find has not gone past.
    uint32_t s_cursor;

    /** Takes a new piece of the stream for a batch, or gives nullptr. */
    uint8_t* LockStream(CGxBuf*& buf, uint32_t vertexSize, uint32_t vertices) {
        CGxPool* pool = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, vertexSize, vertices)->m_pool;

        if (!buf) {
            buf = g_theGxDevicePtr->BufCreate(pool, 0, 0, 0);
        }

        buf->m_itemSize = vertexSize;
        buf->m_itemCount = vertices;
        buf->m_size = vertexSize * vertices;

        // The memory of a stream stays mapped, and stays the buffer's until the GPU is done with it: the threads write
        // after the unlock.
        uint8_t* data = reinterpret_cast<uint8_t*>(g_theGxDevicePtr->BufLock(buf));
        g_theGxDevicePtr->BufUnlock(buf, 0);

        return buf->m_valid ? data : nullptr;
    }

    void WriteEmitter(Emitter& e, const C44Matrix& view, const C44Matrix& viewInverse) {
        CParticleEmitter2* emitter = e.emitter;

        if (emitter->BeginRender(e.first)) {
            uint32_t vertexSize = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVertexSize(GxVBF_PNCT) : GxVertexSize(GxVBF_PCT);
            e.written = emitter->WriteVertices(e.frameOfReference, view, viewInverse, e.data, s_records.m_data + e.firstRecord) * vertexSize;
        }

        memset(e.data + e.written, 0, e.size - e.written);
    }
}

uint32_t CM2ParticleBatches::Write(CM2Scene* scene, M2Element* elements, const uint32_t* indices, uint32_t count) {
    PROFILE_ZONE_N("Particle vertices");
    JOBS_ASSERT_SERIAL();

    s_batches.m_count = 0;
    s_emitters.m_count = 0;
    s_cursor = 0;
    s_pass++;

    uint32_t records = 0;

    // The same steps as CM2SceneRender::Draw.
    for (uint32_t i = 0; i < count; i++) {
        M2Element* element = &elements[indices[i]];

        if (element->m_type == M2_ELEMENT_DOODAD_BATCH) {
            i += element->m_count - 1;
            continue;
        }

        if (element->m_type != M2_ELEMENT_PARTICLE) {
            continue;
        }

        uint32_t vertices;
        uint32_t batched = CM2SceneRender::GetParticleBatch(i, elements, indices, count, vertices);

        // Without its texture the batch is not drawn.
        if (!batched || !TextureGetGxTex(element->emitter->m_texture, 0, nullptr)) {
            i += batched ? batched - 1 : 0;
            continue;
        }

        if (s_batches.m_count == s_bufs.m_count) {
            s_bufs.New(nullptr);
        }

        uint32_t vertexSize = GxVertexSize((element->emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT);
        CGxBuf*& buf = s_bufs.m_data[s_batches.m_count];
        uint8_t* data = LockStream(buf, vertexSize, vertices);

        if (data) {
            s_batches.New({ i, s_emitters.m_count, batched, buf, 0 });

            for (uint32_t j = 0; j < batched; j++) {
                CParticleEmitter2* emitter = elements[indices[i + j]].emitter;
                uint32_t size = emitter->GetDrawnParticles() * emitter->m_vertsPerParticle * vertexSize;
                s_emitters.New({ emitter, element->m_model->m_frameOfReference, data, size, records, j == 0, 0 });
                records += emitter->GetSortRecords();
                data += size;
            }
        }

        i += batched - 1;
    }

    if (!s_batches.m_count) {
        return s_pass;
    }

    if (s_records.m_count < records) {
        s_records.SetCount(records);
    }

    C44Matrix view = scene->m_view;
    view.Translate(*reinterpret_cast<const C3Vector*>(&scene->m_viewInv.d0));
    C44Matrix viewInverse = view.AffineInverse();

    // A thread that leaves the loop does so with an instruction that also empties its write-combining buffers: the
    // vertices are in memory before the draws are sent.
    Jobs::For(s_emitters.m_count, EMITTER_BLOCK, [&view, &viewInverse](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            WriteEmitter(s_emitters.m_data[i], view, viewInverse);
        }
    });

    for (uint32_t i = 0; i < s_batches.m_count; i++) {
        Batch& batch = s_batches.m_data[i];
        const Emitter* emitters = &s_emitters.m_data[batch.firstEmitter];

        for (uint32_t j = batch.emitterCount; j--;) {
            if (emitters[j].written) {
                batch.vertices = static_cast<uint32_t>(emitters[j].data + emitters[j].written - emitters[0].data) / batch.buf->m_itemSize;
                break;
            }
        }
    }

    return s_pass;
}

const CM2ParticleBatches::Batch* CM2ParticleBatches::Find(uint32_t pass, uint32_t index) {
    if (pass != s_pass) {
        return nullptr;
    }

    while (s_cursor < s_batches.m_count && s_batches.m_data[s_cursor].index < index) {
        s_cursor++;
    }

    if (s_cursor == s_batches.m_count) {
        return nullptr;
    }

    const Batch* batch = &s_batches.m_data[s_cursor];

    // A stream that outgrows its pool during the pass takes the memory of all its buffers away.
    return batch->index == index && batch->buf->m_apiSpecific ? batch : nullptr;
}

void CM2ParticleBatches::Destroy() {
    for (uint32_t i = 0; i < s_bufs.m_count; i++) {
        if (s_bufs.m_data[i]) {
            g_theGxDevicePtr->BufDestroy(s_bufs.m_data[i]);
        }
    }

    s_bufs.SetCount(0);
    s_batches.SetCount(0);
    s_emitters.SetCount(0);
    s_records.SetCount(0);
}
