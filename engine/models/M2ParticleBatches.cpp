#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/base/Profile.h"
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/ScreenFogRenderer.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/models/CM2SceneRender.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2LightRecords.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2ParticleBatches.h"
#include "engine/models/M2Scene.h"
#include "engine/models/Refusals.h"
#include "engine/graphics/particles/ParticleRecords.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"

namespace {
    // Emitters of one block of the loop: some microseconds of vertices.
    const uint32_t EMITTER_BLOCK = 4;
    /// Of those whose quads a program makes: much less work each.
    const uint32_t RECORDED_BLOCK = 16;
    const uint32_t LIGHT_BLOCK = 8;

    struct Emitter {
        CParticleEmitter2* emitter;
        const C44Matrix* frameOfReference;
        uint8_t* data;
        uint32_t size;
        uint32_t firstRecord;
        uint32_t first; // Whether it is the first of its batch.
        uint32_t written; // Bytes.
    };

    /**
     * The light setting of emitters that follow each other. A model has several emitters and its setting is longer to write
     * than most of them, so they share its record.
     */
    struct RecordedLight {
        const CM2Lighting* lighting;
        /// That of the place of one emitter, none for the one of the setting.
        std::optional<M2DepthFog> fog;
        uint32_t number;
    };

    const uint32_t NO_LIGHT = 0xFFFFFFFF;

    /** An emitter whose quads a program makes. */
    struct RecordedEmitter {
        CParticleEmitter2* emitter;
        const C44Matrix* frameOfReference;
        ParticleRecords::Setting setting;
        uint32_t light; // In s_lights, or NO_LIGHT.
        uint32_t firstParticle; // In the room of the pass.
        uint32_t firstRecord;
        bool first; // Whether it is the first of its batch.
    };

    TSGrowableArray<CM2ParticleBatches::Batch> s_batches;
    TSGrowableArray<Emitter> s_emitters;
    /// One after the other in the order of the pass, as their records are.
    std::vector<RecordedEmitter> s_recorded;
    std::vector<RecordedLight> s_lights;
    /// What of the pass is in the memory of the renderer.
    ParticleRoom s_room;
    uint32_t s_view;
    /// Room for the emitters that sort their particles.
    TSGrowableArray<CSortableParticleRecord> s_records;
    /// One for each batch of a pass that has vertices, kept from one pass to the next.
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

    void WriteEmitter(Emitter& e, const C44Matrix& view) {
        CParticleEmitter2* emitter = e.emitter;

        if (emitter->BeginRender(e.first)) {
            uint32_t vertexSize = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVertexSize(GxVBF_PNCT) : GxVertexSize(GxVBF_PCT);
            e.written = emitter->WriteVertices(e.frameOfReference, view, e.data, s_records.m_data + e.firstRecord) * vertexSize;
        }

        memset(e.data + e.written, 0, e.size - e.written);
    }

    /**
     * The view of the particles of a pass: their records take them to its space, so its first matrix is the projection alone.
     */
    uint32_t AddView(WorldRenderer& renderer, const CM2Scene& scene, const C44Matrix& view) {
        C44Matrix projection;
        GxXformProjNative(projection);

        GxVk::ViewGpu record = {};
        std::copy_n(&projection.a0, std::size(record.viewProjection), record.viewProjection);
        SetRows(record.toView, view);

        // The lit fog is in the view of the world alone.
        if (const ScreenFogRenderer* const fog = scene.m_placeFogs ? g_theGxDevicePtr->ScreenFog() : nullptr) {
            const ScreenFogGrid grid = fog->Grid();
            record.fogGrid = grid.slot;
            record.fogSampler = grid.sampler;
            record.fogFarEnd = grid.farEnd;
        }

        return renderer.AddView(record);
    }

    /**
     * Whether the records can name a texture. One the game composes may be written again while the frame is made, and the draws
     * before that would show it too; the texels of a file are asked for with its texture.
     */
    bool IsFromFile(HTEXTURE texture, const CGxTex* gxTex) {
        return gxTex->m_userArg == texture;
    }

    uint32_t WrapsOf(const CGxTex& texture) {
        return texture.m_flags.m_wrapU | texture.m_flags.m_wrapV << 1;
    }

    /**
     * Has the records of a batch sample its texture as its own flags say now. A model or a ribbon drawn earlier in the pass sets
     * them for its own use, and what comes after it is drawn with them.
     */
    void SyncWraps(WorldRenderer& renderer, const CM2ParticleBatches::Batch& batch) {
        if (WrapsOf(*batch.texture) == batch.wraps) {
            return;
        }

        // Only Write takes more room, and Find then gives nothing of the pass before.
        STORM_ASSERT(renderer.IsCurrent(s_room));
        const uint32_t word = renderer.TextureWord(batch.texture);

        for (GxVk::ParticleEmitterGpu& emitter : s_room.emitters.subspan(batch.firstEmitter, batch.emitterCount)) {
            emitter.texture = word;
        }
    }

    /**
     * Adds the emitters of a batch to those whose quads a program makes.
     *
     * @param vertices  gets those of the batch
     * @return false when one of them cannot be there: then none is
     */
    bool Record(WorldRenderer& renderer, const CM2Scene& scene, M2Element* elements, const uint32_t* indices, uint32_t batched, CGxTex* texture, uint32_t& particles, uint32_t& vertices, uint32_t& records) {
        const M2Element& first = elements[indices[0]];
        const size_t before = s_recorded.size();
        uint32_t batchParticles = 0;
        uint32_t batchRecords = 0;

        if (!IsFromFile(first.emitter->m_texture, texture)) {
            return false;
        }

        ParticleRecords::Setting setting;
        setting.texture = renderer.TextureWord(texture);
        const bool fogAllowed = g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog);

        for (uint32_t i = 0; i < batched; i++) {
            const M2Element& element = elements[indices[i]];
            CParticleEmitter2* emitter = element.emitter;
            const CM2Lighting* lighting = element.m_model->m_currentLighting;
            setting.style = emitter->m_style.Get(*emitter).value;
            setting.alpha = element.m_alpha;
            setting.fog = fogAllowed && lighting->m_fogScale > 0.0f;

            if (!setting.style) {
                s_recorded.resize(before);
                return false;
            }

            uint32_t light = NO_LIGHT;

            if (emitter->m_particle.material.flags & (CParticleMat::FLAGS::LIT | CParticleMat::FLAGS::FOGGED)) {
                std::optional<M2DepthFog> fog;

                if (setting.fog && (emitter->m_particle.material.flags & CParticleMat::FLAGS::FOGGED)) {
                    fog = scene.PlaceFogAt(emitter->GetPlace(), emitter->IsInWorld() ? nullptr : first.m_model->m_frameOfReference, *lighting);
                }

                if (s_lights.empty() || s_lights.back().lighting != lighting || fog || s_lights.back().fog) {
                    s_lights.push_back({ lighting, fog, 0 });
                }

                light = static_cast<uint32_t>(s_lights.size()) - 1;
            }

            // The place of all is the first one's, as the vertices have it.
            s_recorded.push_back({ emitter, first.m_model->m_frameOfReference, setting, light, particles + batchParticles, records + batchRecords, i == 0 });
            batchParticles += emitter->GetDrawnParticles();
            vertices += emitter->GetDrawnParticles() * emitter->m_vertsPerParticle;
            batchRecords += emitter->GetSortRecords();
        }

        particles += batchParticles;
        records += batchRecords;

        return true;
    }

    uint32_t AddLight(WorldRenderer& renderer, const RecordedLight& light) {
        const M2LightRecord record = MakeLightRecord(*light.lighting, light.fog ? &*light.fog : nullptr);
        return renderer.NumberInRecord(renderer.AddLight(record.light, record.Locals()));
    }

    void WriteRecords(uint32_t number, const C44Matrix& view) {
        const RecordedEmitter& e = s_recorded[number];
        CParticleEmitter2* emitter = e.emitter;
        ParticleRecords::Setting setting = e.setting;
        setting.firstParticle = s_room.firstParticle + e.firstParticle;

        if (e.light != NO_LIGHT) {
            setting.light = s_lights[e.light].number;
        }

        CParticleEmitter2::ParticleXform xform;
        emitter->BeginRender(e.first);
        emitter->RenderParticlesPrep(e.frameOfReference, view, xform);
        emitter->WriteParticles(xform, s_room.particles.data() + e.firstParticle, s_records.m_data + e.firstRecord);
        s_room.emitters[number] = ParticleRecords::MakeEmitter(*emitter, xform, setting);
        s_room.commands[number] = ParticleRecords::MakeCommand(*emitter, s_room.firstEmitter + number);
    }

    /** Writes the light settings of the pass, and refuses the batches whose settings found no room. */
    void WriteLights(WorldRenderer& renderer) {
        Jobs::For(static_cast<uint32_t>(s_lights.size()), LIGHT_BLOCK, [&renderer](uint32_t begin, uint32_t end) {
            for (uint32_t i = begin; i < end; i++) {
                s_lights[i].number = AddLight(renderer, s_lights[i]);
            }
        });

        bool missing = false;

        // Again those that found no room, now that the table may grow.
        for (uint32_t i = 0; i < s_lights.size(); i++) {
            RecordedLight& light = s_lights[i];

            if (!light.number) {
                light.number = AddLight(renderer, light);
            }

            light.number = IsRefused("WOW_PARTICLES_NO_LIGHT", i) ? 0 : light.number;
            missing |= !light.number;
        }

        for (uint32_t i = 0; missing && i < s_batches.m_count; i++) {
            CM2ParticleBatches::Batch& batch = s_batches.m_data[i];

            if (!batch.buf) {
                const auto emitters = std::span(s_recorded).subspan(batch.firstEmitter, batch.emitterCount);
                batch.refused = std::ranges::any_of(emitters, [](const RecordedEmitter& e) { return e.light != NO_LIGHT && !s_lights[e.light].number; });
            }
        }
    }
}

uint32_t CM2ParticleBatches::Write(CM2Scene* scene, M2Element* elements, const uint32_t* indices, uint32_t count) {
    PROFILE_ZONE_N("Particle vertices");
    JOBS_ASSERT_SERIAL();

    s_batches.m_count = 0;
    s_emitters.m_count = 0;
    s_recorded.clear();
    s_lights.clear();
    s_cursor = 0;
    s_pass++;

    // The records stand in for the programs of the game: where these are not wanted, neither is ours.
    const bool wanted = scene->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES && CShaderEffect::s_enableShaders;
    WorldRenderer* renderer = wanted ? g_theGxDevicePtr->World() : nullptr;
    uint32_t records = 0;
    uint32_t particles = 0;
    uint32_t buffers = 0;

    // The same steps as CM2SceneRender::Draw.
    for (uint32_t i = 0; i < count; i++) {
        M2Element* element = &elements[indices[i]];

        if (element->m_type == M2_ELEMENT_DOODAD_BATCH) {
            i += element->m_count - 1;
            continue;
        }

        // The particles of a newer file are not drawn here.
        if (element->m_type != M2_ELEMENT_PARTICLE || (element->m_flags & M2Element::FLAGS::FILE_PARTICLES)) {
            continue;
        }

        uint32_t vertices;
        uint32_t batched = CM2SceneRender::GetParticleBatch(i, elements, indices, count, vertices);

        CGxTex* texture = batched ? TextureGetGxTex(element->emitter->m_texture, 0, nullptr) : nullptr;

        // Without its texture the batch is not drawn.
        if (!texture) {
            i += batched ? batched - 1 : 0;
            continue;
        }

        const uint32_t firstRecorded = static_cast<uint32_t>(s_recorded.size());

        uint32_t recordedVertices = 0;

        if (renderer && !IsRefused("WOW_PARTICLES_NO_RECORD", s_batches.m_count) && Record(*renderer, *scene, elements, indices + i, batched, texture, particles, recordedVertices, records)) {
            s_batches.New({ i, firstRecorded, batched, nullptr, texture, WrapsOf(*texture), recordedVertices, false });
            i += batched - 1;
            continue;
        }

        if (buffers == s_bufs.m_count) {
            s_bufs.New(nullptr);
        }

        uint32_t vertexSize = GxVertexSize((element->emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT);
        CGxBuf*& buf = s_bufs.m_data[buffers];
        uint8_t* data = LockStream(buf, vertexSize, vertices);

        if (data) {
            buffers++;
            s_batches.New({ i, s_emitters.m_count, batched, buf, nullptr, 0, 0, false });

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

    if (!s_recorded.empty()) {
        s_view = AddView(*renderer, *scene, view);

        if (s_view && !IsRefused("WOW_PARTICLES_NO_ROOM", s_pass) && renderer->AddParticles(s_room, particles, static_cast<uint32_t>(s_recorded.size()))) {
            WriteLights(*renderer);
            Jobs::For(static_cast<uint32_t>(s_recorded.size()), RECORDED_BLOCK, [&view](uint32_t begin, uint32_t end) {
                for (uint32_t i = begin; i < end; i++) {
                    WriteRecords(i, view);
                }
            });
        } else {
            for (uint32_t i = 0; i < s_batches.m_count; i++) {
                s_batches.m_data[i].refused = !s_batches.m_data[i].buf;
            }
        }
    }

    // A thread that leaves the loop does so with an instruction that also empties its write-combining buffers: the
    // vertices are in memory before the draws are sent.
    Jobs::For(s_emitters.m_count, EMITTER_BLOCK, [&view](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            WriteEmitter(s_emitters.m_data[i], view);
        }
    });

    for (uint32_t i = 0; i < s_batches.m_count; i++) {
        Batch& batch = s_batches.m_data[i];

        if (!batch.buf) {
            continue;
        }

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
    return batch->index == index && !batch->refused && (!batch->buf || batch->buf->m_apiSpecific) ? batch : nullptr;
}

std::span<const CM2ParticleBatches::Batch> CM2ParticleBatches::Draw(const Batch& batch, M2PASS pass) {
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    CGxBuf* indices = CParticleEmitter2::s_indexBuf;

    if (!indices->m_hasData || !indices->m_valid) {
        CParticleEmitter2::RenderIndices(indices);
    }

    const auto pipelineOf = [pass](const Batch& batch) { return ParticleRecords::MakePipeline(s_recorded[batch.firstEmitter].emitter->m_particle.material, pass != M2PASS_0); };
    const std::span<const Batch> following(&batch, s_batches.m_data + s_batches.m_count);
    const auto drawRun = [&](bool joins) {
        ParticleDraw draw;
        draw.pipeline = pipelineOf(batch);
        SyncWraps(renderer, batch);
        uint32_t emitters = batch.emitterCount;
        size_t drawn = 1;

        for (const Batch& next : following.subspan(1)) {
            if (next.buf || next.refused || next.index != batch.index + emitters || !ParticleRecords::JoinPipelines(draw.pipeline, pipelineOf(next), joins)) {
                break;
            }

            SyncWraps(renderer, next);
            draw.triangles += next.vertices / 2;
            emitters += next.emitterCount;
            drawn++;
        }

        draw.indices = indices;
        draw.view = s_view;
        draw.triangles += batch.vertices / 2;

        return following.first(renderer.DrawParticles(draw, s_room.firstCommand + batch.firstEmitter, emitters) ? drawn : 0);
    };

    const bool joins = renderer.JoinsParticles();
    const std::span<const Batch> drawn = drawRun(joins);

    // The card may refuse the joined pipeline and not that of each blend.
    return drawn.empty() && joins ? drawRun(false) : drawn;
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
    s_recorded.clear();
    s_lights.clear();
    s_room = {};
}
