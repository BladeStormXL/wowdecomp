#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/CRange.h"

// What a vertex of a liquid has; runtime caches retain their native DWORD carriers.
enum LIQUID_VERTEX_FORMAT : uint16_t {
    LIQUID_VERTEX_HEIGHT_DEPTH = 0,
    LIQUID_VERTEX_HEIGHT_TEXCOORD = 1,
    LIQUID_VERTEX_DEPTH_ONLY = 2,
};
