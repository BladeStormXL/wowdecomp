#ifndef ENGINE_SOURCE_TEMPEST_CWFRUSTUM_H
#define ENGINE_SOURCE_TEMPEST_CWFRUSTUM_H

#include <cstddef>
#include <cstdint>
#include "engine/math/geometry/CFrustum.h"
#include "engine/storm/stpl.h"

class CWFrustum : public CFrustum {
    public:
    /* 00F4 */ TSLink<CWFrustum> link;

    CWFrustum();
    CWFrustum(const C3Vector* corners);
    CWFrustum(const CFrustum& frustum);
};

// INLINED
inline CWFrustum::CWFrustum() {
}

// INLINED
inline CWFrustum::CWFrustum(const C3Vector* corners) : CFrustum(corners) {
}

// INLINED
inline CWFrustum::CWFrustum(const CFrustum& frustum) : CFrustum(frustum) {
}

#endif
