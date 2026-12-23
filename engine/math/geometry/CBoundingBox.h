#ifndef ENGINE_SOURCE_TEMPEST_CBOUNDINGBOX_H
#define ENGINE_SOURCE_TEMPEST_CBOUNDINGBOX_H

#include <cstddef>
#include <cstdint>
#include "engine/math/CRange.h"

class CBoundingBox {
    public:
    CRange x;
    CRange y;
    CRange z;
};

#endif
