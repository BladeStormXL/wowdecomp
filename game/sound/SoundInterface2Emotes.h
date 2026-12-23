#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2EMOTES_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2EMOTES_H

#include <cstddef>
#include <cstdint>
#include "game/data/Types.h"

struct TEXTEMOTELOOKUP {
    int32_t m_soundIds[NUM_RACES + 1][2];
    int32_t m_emotesTextId;

    TEXTEMOTELOOKUP();
};

#endif
