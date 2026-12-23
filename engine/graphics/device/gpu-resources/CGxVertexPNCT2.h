#ifndef ENGINE_SOURCE_GX_CGXVERTEXPNCT2_H
#define ENGINE_SOURCE_GX_CGXVERTEXPNCT2_H

#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"

// GxVBF_PNCT2: position, normal, packed BGRA color and two UV sets, 44 bytes.
class CGxVertexPNCT2 {
    public:
    C3Vector p;
    C3Vector n;
    CImVector c;
    C2Vector tc[2];
};

#endif
