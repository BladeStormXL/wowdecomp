#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_MOPAQ_MPQSTACK_CACHE_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_MOPAQ_MPQSTACK_CACHE_H

#include <cstddef>
#include <cstdint>

namespace System_Mopaq {
struct CacheData {
    uint8_t unused_0000[4];
    uint32_t unused_0004;
    uint8_t unused_0008[16];
    uint64_t unused_0018;
    uint32_t unused_0020;
    uint32_t unused_0024;
    uint32_t unused_0028;
    uint8_t unused_002C[1];
    uint8_t unused_002D;
    uint8_t unused_002E[10];
    uint32_t unused_0038;
    uint32_t unused_003C;
    uint8_t unused_0040[20];
    uint32_t unused_0054;
};
}

#endif
