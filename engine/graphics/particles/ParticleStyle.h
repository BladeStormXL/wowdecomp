#pragma once

#include "engine/graphics/device/WorldRenderer.h"

class CParticleEmitter2;

/**
 * The style of an emitter in the records of the renderer (WorldRenderer::CreateParticleStyle), made when the emitter is first
 * drawn. A copy of the emitter asks for its own, which is the same number as long as they are alike.
 */
class ParticleStyle {
    public:
    ParticleStyle() = default;
    ParticleStyle(const ParticleStyle&) = delete;
    ParticleStyle& operator=(const ParticleStyle&) = delete;
    ~ParticleStyle() { this->Forget(); }

    /// None when there is no memory for it.
    ParticleStyleNumber Get(const CParticleEmitter2& emitter);
    /// When what the style says of the emitter has changed.
    void Forget();

    private:
    ParticleStyleNumber m_number;
};
