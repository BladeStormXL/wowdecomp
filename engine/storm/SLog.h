#ifndef ENGINE_SOURCE_STORM_SOURCE_SLOG_H
#define ENGINE_SOURCE_STORM_SOURCE_SLOG_H

#include <cstdint>
#include <windows.h>
#include "engine/storm/storm.h"

struct HLOCKEDLOG__ {
    int32_t unused;
};

typedef HLOCKEDLOG__* HLOCKEDLOG;

struct _LOG {
    HSLOG log;
    _LOG* next;
    char filename[MAX_PATH];
    void* file;
    uint32_t flags;
    uint32_t bufferused;
    uint32_t pendpoint;
    int32_t indent;
    int32_t timeStamp;
    char buffer[65536];
};

#endif
