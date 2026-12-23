#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

struct FOOTSTEPSNDCACHE : public TSHashObject<FOOTSTEPSNDCACHE, HASHKEY_NONE> {
    TSGrowableArray<uint32_t> m_sounds;
    TSGrowableArray<uint32_t> m_splashSounds;

    FOOTSTEPSNDCACHE();
};
