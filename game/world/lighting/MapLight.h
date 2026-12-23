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
    /* 0024 */ C3Vector position;
    /* 0030 */ CAaBox bbox;
    /* 0048 */ CAaSphere sphere;
    /* 0058 */ CM2Light light;
    // 0.5.3 names match the 3.3.5 creation and bounds paths; retain the CM2Light layout.
    /* 00C4 */ float attenStart;
    /* 00C8 */ float attenEnd;
    /* 00CC */ float attenDenom;
    /* 00D0 */ uint8_t dynamic;
    /* 00D1 */ uint8_t excludeFromMapObjLighting;
    /* 00D2 */ uint8_t unused_00D2;
    /* 00D3 */ uint8_t unused_00D3;

    CMapLight();
    ~CMapLight();
};

class CMapCacheLight {
    public:
    /* 0000 */ uint8_t unused_0000[132];
};

#endif
