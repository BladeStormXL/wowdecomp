#pragma once

#include <cstddef>
#include <cstdint>
#include "game/data/Types.h"

struct TEXTEMOTELOOKUP {
    int32_t m_soundIds[NUM_RACES + 1][2];
    int32_t m_emotesTextId;

    TEXTEMOTELOOKUP();
};
