#pragma once

#include <cstdint>
#include <vector>
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/particles/ParticleSystem2.h"

/**
 * What an emitter is in the records our program of particles reads (Records.h): it makes the quads that
 * CParticleEmitter2::BuildVertex makes on the processor.
 */
namespace ParticleRecords {

/**
 * What the scene knows of an emitter in one frame.
 */
struct Setting {
    /// ParticleStyleNumber.
    uint32_t style = 0;
    /// In the space of the view, as a record holds it (WorldRenderer::NumberInRecord).
    uint32_t light = 0;
    /// WorldRenderer::TextureWord.
    uint32_t texture = 0;
    uint32_t firstParticle = 0;
    /// Of the model: what an alpha key needs follows it.
    float alpha = 1.0f;
    /// The light setting has a fog.
    bool fog = false;
};

/**
 * The rows of the style of an emitter, for WorldRenderer::CreateParticleStyle. They hold what its file says and the colours it was
 * given, and nothing that changes from one frame to the next. The random numbers of the twinkle have to be there
 * (ParticleSystemManager::GetInstance).
 */
std::vector<GxVk::ParticleRowGpu> MakeStyle(const CParticleEmitter2& emitter);

GxVk::ParticleEmitterGpu MakeEmitter(const CParticleEmitter2& emitter, const CParticleEmitter2::ParticleXform& xform, const Setting& setting);

/**
 * @param emitterNumber  of its record
 */
ParticleCommand MakeCommand(const CParticleEmitter2& emitter, uint32_t emitterNumber);

/**
 * @param fades  in the passes that blend, what is opaque or has an alpha key is blended too
 */
WorldPipeline MakePipeline(const CParticleMat& material, bool fades);

/**
 * Makes a pipeline one that can also draw what another is for, in the same draw.
 *
 * @param joins  WorldRenderer::JoinsParticles
 * @return false, and nothing changes, when there is none for both
 */
bool JoinPipelines(WorldPipeline& pipeline, const WorldPipeline& other, bool joins);

/**
 * Has the pipelines of all emitters made ahead, by a thread of the renderer. There are few, and the model of a spell is drawn too
 * soon after it is loaded to ask only then: the first effect of a kind would hold up its frame.
 */
void PreparePipelines(WorldRenderer& renderer);

} // namespace ParticleRecords
