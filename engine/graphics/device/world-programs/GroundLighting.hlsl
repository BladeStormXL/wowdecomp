// What the ground of a view receives from the shadow maps and from the lamps, drawn into pictures of the screen for programs that have
// no maps and no lamps of their own (GroundLighting.h). The light is that of our own program, from the same functions.
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

[[vk::push_constant]] GroundLightingPush g_push;

#include "engine/graphics/device/world-programs/GroundLight.hlsli"

struct GroundInput {
    [[vk::location(GXVK_GROUND_POSITION)]] float3 position : POSITION;
    [[vk::location(GXVK_GROUND_NORMAL)]] float3 normal : NORMAL;
    [[vk::builtin("DrawIndex")]] uint draw : DRAW;
};

struct ShadowVaryings {
    // 18: Invariant. The two pictures share their depth.
    [[vk::ext_decorate(18)]] precise float4 position : SV_Position;
    ShadowPlace shadow;
};

struct LampVaryings {
    [[vk::ext_decorate(18)]] precise float4 position : SV_Position;
    /// Relative to the origin of the view.
    [[vk::location(0)]] float3 place : PLACE;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] nointerpolation uint2 lamps : LAMPS;
};

float4 ToScreen(ViewGpu view, float3 position) {
    precise float4 place = mul(float4(position, 1.0), view.viewProjection);
    place.y = -place.y;
    return place;
}

ShadowVaryings GroundShadowVs(GroundInput input) {
    ShadowVaryings output;
    const ViewGpu view = GetView();
    const float3 position = input.position + g_push.shift;
    output.position = ToScreen(view, position);
    output.shadow = FindGroundShadow(GetLight(g_push.light).shadow, position, SafeNormalize(input.normal), dot(view.toView[2], float4(position, 1.0)));
    return output;
}

/// Red: the share of what casts the shadows that arrives. Green: that of the ambient light, all of it.
float4 GroundShadowPs(ShadowVaryings input) : SV_Target {
    return float4(ShadowShare(input.shadow, 1.0), 1.0, 0.0, 1.0);
}

LampVaryings GroundLampsVs(GroundInput input) {
    LampVaryings output;
    const float3 position = input.position + g_push.shift;
    output.position = ToScreen(GetView(), position);
    output.place = position;
    output.normal = input.normal;
    const float3 middle = g_push.draws.Get().at[g_push.firstDraw + input.draw].middle + g_push.shift;
    output.lamps = NearestLamps(GetLight(g_push.light), g_push.lampsOfChunk, middle);
    return output;
}

float4 GroundLampsPs(LampVaryings input) : SV_Target {
    return float4(LampsReceived(GetLight(g_push.light), input.lamps, input.place, SafeNormalize(input.normal)), 1.0);
}
