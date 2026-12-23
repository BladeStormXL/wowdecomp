#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"

struct CGxVertexPCT0 {
    public:
    C3Vector p;
    CImVector c;
    C2Vector tc;
};
