#ifndef ENGINE_SOURCE_GX_CGXGAMMARAMP_H
#define ENGINE_SOURCE_GX_CGXGAMMARAMP_H

#include <cstddef>
#include <cstdint>

struct CGxGammaRamp {
    uint16_t red [256];
    uint16_t green [256];
    uint16_t blue [256];

    void Set(float gamma);
};

#endif
