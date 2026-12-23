#ifndef ENGINE_SOURCE_SERVICES_PARTICLESYSTEM_H
#define ENGINE_SOURCE_SERVICES_PARTICLESYSTEM_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class CParticle {
    public:
    float m_age;
    uint8_t unused_0004[0x24];

    ~CParticle();
};

class CParticleEmitter {
    public:
    int32_t m_refCount;
    uint8_t unused_0004[0x2C];
    TSGrowableArray<CParticle> m_particles;
    TSGrowableArray<uint32_t> m_liveList;
    TSGrowableArray<uint32_t> m_freeList;

    ~CParticleEmitter();
    void DecRef();
};

#endif
