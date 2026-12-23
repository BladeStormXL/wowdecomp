#ifndef ENGINE_SOURCE_STORM_SOURCE_SRGN_H
#define ENGINE_SOURCE_STORM_SOURCE_SRGN_H

#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"

struct HLOCKEDRGN__ {
    int32_t unused;
};

typedef HLOCKEDRGN__* HLOCKEDRGN;

struct _SOURCE {
    RECTF rect;
    void* param;
    int32_t sequence;
    uint32_t flags;
};

struct _FOUNDPARAM {
    void* param;
    int32_t sequence;
};

struct RGN : TSHashObject<RGN, HASHKEY_NONE> {
    TSGrowableArray<_SOURCE> source;
    TSGrowableArray<RECTF> combined;
    TSGrowableArray<_FOUNDPARAM> foundparams;
    RECTF foundparamsrect;
    int32_t sequence;
    int32_t dirty;

    ~RGN();
};

#endif
