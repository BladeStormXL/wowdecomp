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
    /// The renderer's numbers, as a record holds them (WorldRenderer::NumberInRecord).
    uint32_t style = 0;
    /// In the space of the view.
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

} // namespace ParticleRecords
