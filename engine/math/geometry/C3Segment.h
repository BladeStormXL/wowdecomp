#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"

struct C3Segment {
    C3Vector start;
    C3Vector end;

    C3Vector Lerp(float t) const;
};
