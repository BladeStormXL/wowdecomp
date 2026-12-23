#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "game/world/liquid/Liquid.h"

class CM2Lighting;

namespace Liquid {
    class CClientEnvironment : public IEnvironment {
        public:
        static CClientEnvironment* Create(int32_t customLight);

        int32_t m_interiorFog;
        int32_t m_customLight;

        void Release() override;
        void SetInteriorFog(int32_t interiorFog) override;
        void SelectLights(CM2Lighting* lighting) override;
    };

    extern CDataAllocator s_clientEnvironmentAllocator;

    void ClearClientEnvironments();
}
