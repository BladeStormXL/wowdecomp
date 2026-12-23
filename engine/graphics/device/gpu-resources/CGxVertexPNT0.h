#ifndef ENGINE_SOURCE_GX_CGXVERTEXPNT0_H
#define ENGINE_SOURCE_GX_CGXVERTEXPNT0_H

#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"

// GxVBF_PNT: 32-byte position/normal/one-UV records in locked vertex buffers.
// SSE skinning stores four floats at p and n, then overwrites tc[0].
struct CGxVertexPNT0 {
    C3Vector p;
    C3Vector n;
    C2Vector tc[1];
};

#endif
