#ifndef ENGINE_SOURCE_TEMPEST_CWFRUSTUM_H
#define ENGINE_SOURCE_TEMPEST_CWFRUSTUM_H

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

inline CWFrustum::CWFrustum() {
}

inline CWFrustum::CWFrustum(const C3Vector* corners) : CFrustum(corners) {
}

inline CWFrustum::CWFrustum(const CFrustum& frustum) : CFrustum(frustum) {
}

#endif
