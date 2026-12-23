#ifndef ENGINE_SOURCE_TEMPEST_C4PLANE_H
#define ENGINE_SOURCE_TEMPEST_C4PLANE_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"

class C4Plane {
    public:
    C3Vector n;
    float d;

    C4Plane();
    void From3Pos(const C3Vector& p0, const C3Vector& p1, const C3Vector& p2);
};

#endif
