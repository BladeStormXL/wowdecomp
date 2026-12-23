#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2WATER_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2WATER_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/sound/SoundInterface2.h"

struct SI2WaterSound {
    float m_distanceSq;
    C3Vector m_position;
    int32_t m_soundKitId;
    SI2SoundHandle m_object;
    BOOL m_valid;
    int32_t m_moved;
};

#endif
