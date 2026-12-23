#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/math/geometry/CFrustum.h"
#include "engine/storm/stpl.h"

class CWFrustum : public CFrustum {
    public:
    TSLink<CWFrustum> link;

    CWFrustum();
    CWFrustum(const C3Vector* corners);
    CWFrustum(const CFrustum& frustum);
};

inline CWFrustum::CWFrustum() = default;

inline CWFrustum::CWFrustum(const C3Vector* corners) : CFrustum(corners) {
}

inline CWFrustum::CWFrustum(const CFrustum& frustum) : CFrustum(frustum) {
}
