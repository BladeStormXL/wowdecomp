#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/CRange.h"

class CBoundingBox {
    public:
    CRange x;
    CRange y;
    CRange z;
};
