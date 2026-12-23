#ifndef WOW_SOURCE_UI_DBCACHEHASH_NAME_H
#define WOW_SOURCE_UI_DBCACHEHASH_NAME_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

struct DBCACHETRAILER_GUID {
    uint64_t m_key;
    uint8_t m_loaded;
    uint8_t unused_0009 [3];
    TSList<void> m_callbacks;
    uint8_t m_noSave;
    uint8_t m_cbInUse;
    uint8_t m_invalidatePending;
    uint8_t unused_001B;
    TSLink<void> m_pendingLink;
    uint32_t m_pad24;
};

#endif
