// Puts what one map of the sun holds into another one, which sees the same place in the same light, nearer or from farther away.

#include "engine/graphics/device/world-programs/SunMapsPush.h"

[[vk::push_constant]] SunMapsPush g_push;

[[vk::binding(0, 0)]] Texture2D g_images[];

/// One triangle over all of the map: the caller cuts it.
float4 SunMapVs(uint vertex : SV_VertexID) : SV_Position {
    return float4(vertex == 1 ? 3.0 : -1.0, vertex == 2 ? 3.0 : -1.0, 0.0, 1.0);
}

float SunMapPs(float4 pixel : SV_Position) : SV_Depth {
    const float3 place = float3(pixel.xy * (2.0 / g_push.size) - 1.0, 1.0);
    const float2 from = float2(dot(g_push.across.xyz, place), dot(g_push.down.xyz, place));

    if (any(abs(from) >= 1.0)) {
        discard;
    }

    const float held = g_images[g_push.image].Load(int3(int2((from * 0.5 + 0.5) * g_push.size), 0)).r;

    // Nothing is there.
    if (held >= 1.0) {
        discard;
    }

    return dot(g_push.depth, float4(from, held, 1.0));
}
