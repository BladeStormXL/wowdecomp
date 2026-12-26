#pragma once

#include <cstddef>
#include <cstdint>
#include "game/data/dbc/RecordTable.h"
#include "game/data/records/VideoHardwareRec.h"

struct CpuHardware {
    uint32_t farclipIdx;
    uint32_t animatingDoodadIdx;
    uint32_t waterLODIdx;
    uint32_t particleDensityIdx;
    uint32_t smallCullDistIdx;
    uint32_t unitDrawDistIdx;
};

struct SoundHardware {
    uint32_t numChannels;
    bool fivePointOne;
    uint8_t unused_0005[3];
};

extern RecordTable<VideoHardwareRec> g_videoHardwareDB;
