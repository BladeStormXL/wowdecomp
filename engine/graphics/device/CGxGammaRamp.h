#pragma once

#include <cstddef>
#include <cstdint>

struct CGxGammaRamp {
    uint16_t red [256];
    uint16_t green [256];
    uint16_t blue [256];

    void Set(float gamma);
};
