#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2WATER_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2WATER_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/sound/SoundInterface2.h"

struct SI2WaterSound {
    /* 0000 */ float m_distanceSq;
    /* 0004 */ C3Vector m_position;
    /* 0010 */ int32_t m_soundKitId;
    /* 0014 */ SI2SoundHandle m_object;
    /* 0028 */ BOOL m_valid;
    /* 002C */ int32_t m_moved;
};

#endif
