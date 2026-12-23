#pragma once

#include <cstddef>
#include <cstdint>
#include "game/sound/Types.h"

struct IMPACTSOUND {
    int32_t m_soundId;
    int32_t m_critSoundId;

    IMPACTSOUND();
};

struct IMPACTSOUNDARRAY {
    IMPACTSOUND m_sounds[10][NUM_WEAPONMATERIALS];
};
