#include <cstddef>
#include <cstdint>
#include "engine/graphics/particles/ParticleSystem.h"
#include "engine/storm/storm.h"

CParticle::~CParticle() {
    this->m_age = 0.0f;
}

CParticleEmitter::~CParticleEmitter() = default;

void CParticleEmitter::DecRef() {
    if (this->m_refCount-- == 1) {
        delete this;
    }
}
