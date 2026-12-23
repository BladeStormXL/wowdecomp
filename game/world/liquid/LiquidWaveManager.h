#ifndef WOW_SOURCE_WORLDCLIENT_LIQUIDWAVEMANAGER_H
#define WOW_SOURCE_WORLDCLIENT_LIQUIDWAVEMANAGER_H

#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/math/C3Vector.h"
#include "game/world/liquid/Liquid.h"

namespace Liquid {
    struct SWave {
        float m_x;
        float m_y;
        float m_dirX;
        float m_dirY;
        float m_speed;
        float m_length;
        float m_amplitude;
        float unk_001C;
    };

    struct SWaveData {
        uint8_t unused_0000[72];
        SWave m_waves[3];
    };

    class CWaveManager : public IInstanceParams {
        public:
        static float s_fadeOutTime;
        static float s_fadeInTime;

        static CWaveManager* Create();

        int32_t m_refCount;
        SWaveData m_data;
        float m_time[3];
        float m_duration[3];
        SWave m_waves[3];

        virtual void AddRef();
        virtual void Release();
        virtual void* GetData();
        virtual int32_t GetCount();

        CWaveManager();
        void PrepareRenderTransform(const C3Vector* camPos);
    };

    extern CDataAllocator s_waveManagerAllocator;

    void ClearWaveManagers();
}

#endif
