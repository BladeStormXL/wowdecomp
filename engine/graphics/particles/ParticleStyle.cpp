#include "engine/graphics/particles/ParticleStyle.h"
#include <utility>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/particles/ParticleRecords.h"
#include "engine/storm/storm.h"

ParticleStyleNumber ParticleStyle::Get(const CParticleEmitter2& emitter) {
    WorldRenderer& renderer = *g_theGxDevicePtr->World();

    if (!this->m_number.value) {
        this->m_number = renderer.CreateParticleStyle(ParticleRecords::MakeStyle(emitter));
    } else {
#ifdef WOWDECOMP_ASSERTIONS
        // Rows that are alike have one number: another one is a change that nobody told of.
        const ParticleStyleNumber now = renderer.CreateParticleStyle(ParticleRecords::MakeStyle(emitter));
        STORM_ASSERT(now.value == this->m_number.value);
        renderer.DestroyParticleStyle(now);
#endif
    }

    return this->m_number;
}

void ParticleStyle::Forget() {
    const ParticleStyleNumber number = std::exchange(this->m_number, {});

    // The last models may outlive the device.
    WorldRenderer* renderer = g_theGxDevicePtr ? g_theGxDevicePtr->World() : nullptr;

    if (number.value && renderer) {
        renderer->DestroyParticleStyle(number);
    }
}
