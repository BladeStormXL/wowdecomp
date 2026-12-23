#ifndef ENGINE_SOURCE_TEMPEST_CAASPHERE_H
#define ENGINE_SOURCE_TEMPEST_CAASPHERE_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"

class CAaSphere {
    public:
    static CAaSphere BoundingAccurate(const CAaSphere* spheres, uint32_t count);
    static CAaBox FindExtrema(const CAaSphere* spheres, uint32_t count);

    C3Vector c;
    float r;

    CAaSphere();
    CAaBox Box() const;
};

#endif
