#ifndef ENGINE_SOURCE_GX_CGXVERTEXPC_H
#define ENGINE_SOURCE_GX_CGXVERTEXPC_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"

struct CGxVertexPC {
    C3Vector p;
    CImVector c;
};

#endif
