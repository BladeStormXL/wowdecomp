#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include "engine/graphics/particles/GfxSingletonManager.h"
#include "engine/graphics/particles/ParticleSystem.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/particles/RibbonEmitter.h"
#include "engine/storm/storm.h"
#include "engine/math/crandom.h"

static float s_scaler = 1.0f;

ParticleSystemManager* ParticleSystemManager::s_instance;

RibbonManager* RibbonManager::s_instance;

float ParticleSystemManager::GetScaler() {
    return s_scaler;
}

void ParticleSystemManager::SetScaler(float scaler) {
    if (scaler < 0.0f) {
        s_scaler = 0.0f;
    } else if (scaler < 1.0f) {
        s_scaler = scaler;
    } else {
        s_scaler = 1.0f;
    }
}

void ParticleSystemManager::Flush() {
    for (uint32_t i = this->emitters.Count(); i; i--) {
        this->emitters[i - 1]->DecRef();
    }

    this->emitters.m_count = 0;

    for (uint32_t i = this->emitters2.Count(); i; i--) {
        this->emitters2[i - 1]->DecRef();
    }

    this->emitters2.m_count = 0;

    for (uint32_t i = this->pendingEmitters.Count(); i; i--) {
        this->pendingEmitters[i - 1]->DecRef();
    }

    this->pendingEmitters.m_count = 0;

    for (uint32_t i = this->pendingEmitters2.Count(); i; i--) {
        this->pendingEmitters2[i - 1]->DecRef();
    }

    this->pendingEmitters2.m_count = 0;
}

CParticleEmitter2* ParticleSystemManager::DuplicateEmitter(const CParticleEmitter2* emitter, int32_t copyParticles) {
    if (!emitter) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    CParticleEmitter2* duplicate = const_cast<CParticleEmitter2*>(emitter)->Clone(copyParticles);
    duplicate->AddRef();
    *this->emitters2.New() = duplicate;

    return duplicate;
}

void RibbonManager::Flush() {
    for (uint32_t i = this->emitters.Count(); i; i--) {
        this->emitters[i - 1]->DecRef();
    }

    this->emitters.m_count = 0;

    for (uint32_t i = this->pendingEmitters.Count(); i; i--) {
        this->pendingEmitters[i - 1]->DecRef();
    }

    this->pendingEmitters.m_count = 0;
}

ParticleSystemManager* ParticleSystemManager::GetInstance() {
    if (ParticleSystemManager::s_instance) {
        return ParticleSystemManager::s_instance;
    }

    void* mem = SMemAlloc(sizeof(ParticleSystemManager), __FILE__, __LINE__, 0);
    ParticleSystemManager::s_instance = mem ? new (mem) ParticleSystemManager : nullptr;

    CRndSeed randSeed((rand() << 16) | static_cast<uint16_t>(rand()));

    for (uint32_t i = 0; i < CParticleEmitter2::RND_TABLE_SIZE; i++) {
        CParticleEmitter2::s_rndTable[i] = CRandom::ufloat_(randSeed);
    }

    CParticleEmitter2::Init();
    STORM_ASSERT(ParticleSystemManager::s_instance);

    return ParticleSystemManager::s_instance;
}

ParticleSystemManager::~ParticleSystemManager() {
    this->Flush();
}

void ParticleSystemManager::Destroy() {
    if (ParticleSystemManager::s_instance) {
        CParticleEmitter2::Destroy();
        delete ParticleSystemManager::s_instance;
    }

    ParticleSystemManager::s_instance = nullptr;
}

void RibbonManager::Destroy() {
    delete RibbonManager::s_instance;
    RibbonManager::s_instance = nullptr;
}

RibbonManager::~RibbonManager() {
    this->Flush();
}
