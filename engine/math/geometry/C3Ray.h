#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"

class C3Ray {
    public:
    static C3Ray FromStartEnd(const C3Vector& start, const C3Vector& end, bool normalize);

    C3Vector origin;
    C3Vector dir;
};
