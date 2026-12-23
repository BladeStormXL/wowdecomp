#ifndef WOW_SOURCE_WORLDCLIENT_ZONES_H
#define WOW_SOURCE_WORLDCLIENT_ZONES_H

#include <cstdint>
#include "engine/math/geometry/CAaRect.h"

class C2Vector;

struct ZonePath {
    C2Vector* m_points;
    int32_t m_pointCount;
    float m_offsetX;
    float m_offsetY;
    const char* m_path;
    CAaRect m_bounds; // Transformed polygon XY bounds, expanded by 50 after loading.

    ZonePath(const char* path);
    ~ZonePath();
};

struct Zone {
    int32_t m_mapID;
    int32_t unused_0004;
    int32_t m_lightID;
    ZonePath m_zonePath;
};

#endif
