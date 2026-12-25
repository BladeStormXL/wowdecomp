#pragma once

// The push constants of SunMaps.hlsl. Read by C++ and by HLSL.

#include "engine/graphics/device/world-programs/Records.h"

#ifdef __cplusplus
namespace GxVk {
#endif

struct SunMapsPush {
    /// Where a place of the map that is drawn is in the map that is read, both from -1 to 1: times its place across, its place down, and 1.
    float4 across;
    float4 down;
    /// The depth that is drawn: times the place in the map that is read, the depth held there, and 1.
    float4 depth;
    /// The slot of the map that is read.
    uint image;
    /// The texels on a side of both.
    float size;
};

#ifdef __cplusplus
static_assert(sizeof(SunMapsPush) == 56);

} // namespace GxVk
#endif
