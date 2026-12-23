#ifndef ENGINE_SOURCE_GX_CGXDEVICE_EMERGENCYMEM_H
#define ENGINE_SOURCE_GX_CGXDEVICE_EMERGENCYMEM_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class EmergencyMem {
    public:
    TSGrowableArray<uint8_t> m_data;
    bool m_lock;
    uint8_t unused_0011[3];

    EmergencyMem();
    void* Lock(uint32_t size);
    void Unlock();
};

#endif
