#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/graphics/images/Types.h"
#include "engine/storm/stpl.h"

class CMipBitsCache {
    public:
    MipBits* m_bits;
    TSLink<CMipBitsCache> m_link;

    CMipBitsCache();
    ~CMipBitsCache();
};
