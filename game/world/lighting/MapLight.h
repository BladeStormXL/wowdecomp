#ifndef WOW_SOURCE_WORLDCLIENT_MAPLIGHT_H
#define WOW_SOURCE_WORLDCLIENT_MAPLIGHT_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Light.h"
#include "game/world/map/MapBaseObj.h"

class CMapLight : public CMapBaseObj {
    public:
    C3Vector position;
    CAaBox bbox;
    CAaSphere sphere;
    CM2Light light;
    // 0.5.3 names match the 3.3.5 creation and bounds paths; retain the CM2Light layout.
    float attenStart;
    float attenEnd;
    float attenDenom;
    uint8_t dynamic;
    uint8_t excludeFromMapObjLighting;
    uint8_t unused_00D2;
    uint8_t unused_00D3;

    CMapLight();
    ~CMapLight();
};

class CMapCacheLight {
    public:
    uint8_t unused_0000[132];
};

#endif
