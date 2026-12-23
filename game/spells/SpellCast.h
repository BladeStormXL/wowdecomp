#ifndef WOW_SOURCE_MAGIC_SPELLCAST_H
#define WOW_SOURCE_MAGIC_SPELLCAST_H

#include <cstddef>
#include <cstdint>
#include <windows.h>

class SpellCast {
    public:
    uint32_t unused_0000;
    uint32_t unused_0004;
    uint8_t unused_0008 [304];
    uint32_t unused_0138;
    uint32_t m_dwordC;
    uint32_t unused_0140;
    uint32_t unused_0144;
};

#endif
