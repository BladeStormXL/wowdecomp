// The shadow a surface of the world receives from the maps of a ShadowGpu, as the programs of the game compute it. After
// Tables.hlsli.
//
// The near map holds what moves around the player, and three bands, each wider than the one before, hold the rest. The nearest
// band that covers a point answers for it; past the last one nothing is in shadow.

#include "engine/graphics/device/shader-translator/Interface.h"

/// A shadow takes that much of the light away, never all of it.
static const float SHADOW_STRENGTH = 0.3;
/// Of a map, from its middle (0) to its border (1): past it nothing is read, for the filter not to go out of the map.
static const float SHADOW_MAP_END = 0.99;
/// The near map fades out over this much of its size, the last band over less.
static const float SHADOW_NEAR_FADE = 0.29;
static const float SHADOW_FAR_FADE = 0.09;
/// Under this, what is left of a shadow does not show: the map is not read.
static const float SHADOW_LEAST_FADE = 0.01;
/// From this distance on, the near map is filtered with fewer texels.
static const float SHADOW_FINE_DISTANCE = 10.0;

/// Around the middle, in texels. The coarse filter takes every second one.
static const float2 SHADOW_TAPS[8] = {
    float2(0.8, -1.0), float2(-0.2, -0.8), float2(0.2, -0.6), float2(1.0, -0.4), float2(-0.6, -0.2), float2(0.6, 0.2), float2(-1.0, -0.4), float2(-0.4, -0.6),
};
static const uint SHADOW_FINE = 1;
static const uint SHADOW_COARSE = 2;

/// Where a surface is in the maps: what the vertices give to the pixels.
struct ShadowPlace {
    /// In the near map, and the distance along the view in w.
    [[vk::location(5)]] float4 nearDistance : SHADOW0;
    /// In the bands. In w: the height over ShadowGpu::cutoff, how much the surface faces the light, and the size of a texel.
    [[vk::location(6)]] float4 band0Height : SHADOW1;
    [[vk::location(7)]] float4 band1Facing : SHADOW2;
    [[vk::location(8)]] float4 band2Texel : SHADOW3;
    /// The slots of the four maps, packed as those of a stage (Interface.h).
    [[vk::location(9)]] nointerpolation uint4 maps : SHADOW4;
    /// GXVK_SHADOW_*.
    [[vk::location(10)]] nointerpolation uint rule : SHADOW5;
};

uint GetMapSlots(uint textureWord) {
    const uint2 slots = GetTextureSlots(textureWord);
    const bool compared = (textureWord >> GXVK_TEXTURE_SAMPLER_SHIFT) & GXVK_SAMPLER_COMPARE;
    return slots.x | slots.y << GXVK_STAGE_SAMPLER_SHIFT | (compared ? GXVK_STAGE_COMPARE : 0);
}

/// @param number  of a ShadowGpu, 0 for no shadow
/// @param normal  of length 1
ShadowPlace FindShadow(uint number, float3 position, float3 normal, float distance) {
    ShadowPlace place = (ShadowPlace)0;

    if (number != 0) {
        const ShadowGpu shadow = GetShadow(number);
        const float4 from = float4(position, 1.0);
        place.nearDistance = float4(mul(shadow.toMap[0], from), distance);
        place.band0Height = float4(mul(shadow.toMap[1], from), dot(shadow.cutoff, from));
        place.band1Facing = float4(mul(shadow.toMap[2], from), dot(shadow.direction, normal));
        place.band2Texel = float4(mul(shadow.toMap[3], from), shadow.texel);
        place.maps = uint4(GetMapSlots(shadow.maps[0]), GetMapSlots(shadow.maps[1]), GetMapSlots(shadow.maps[2]), GetMapSlots(shadow.maps[3]));
        place.rule = shadow.rule;
    }

    return place;
}

/// How far a point is from the middle of a map, 1 on its border.
float MapEdge(float3 place) {
    return max(abs(place.x), abs(place.y));
}

float MapFade(float3 place, float fade) {
    return saturate((SHADOW_MAP_END - MapEdge(place)) / fade);
}

/// The share of the light that passes, from the texels around a point.
/// @param step  SHADOW_FINE or SHADOW_COARSE
float ReadMap(uint map, float3 place, float texel, uint step) {
    const uint image = map & ((1u << GXVK_STAGE_SAMPLER_SHIFT) - 1);
    const uint filter = (map & ~GXVK_STAGE_COMPARE) >> GXVK_STAGE_SAMPLER_SHIFT;
    const float2 middle = place.xy * 0.5 + 0.5;
    float sum;

    // A depth texture is compared by the hardware, which mixes the four texels around. Another holds distances.
    [branch] if (map & GXVK_STAGE_COMPARE) {
        sum = g_images[NonUniformResourceIndex(image)].SampleCmpLevelZero(g_comparisonSamplers[NonUniformResourceIndex(filter)], middle, place.z);

        for (uint i = 0; i < 8; i += step) {
            sum += g_images[NonUniformResourceIndex(image)].SampleCmpLevelZero(g_comparisonSamplers[NonUniformResourceIndex(filter)], middle + SHADOW_TAPS[i] * texel, place.z);
        }
    } else {
        sum = g_images[NonUniformResourceIndex(image)].SampleLevel(g_samplers[NonUniformResourceIndex(filter)], middle, 0.0).r >= place.z;

        for (uint i = 0; i < 8; i += step) {
            sum += g_images[NonUniformResourceIndex(image)].SampleLevel(g_samplers[NonUniformResourceIndex(filter)], middle + SHADOW_TAPS[i] * texel, 0.0).r >= place.z;
        }
    }

    return sum / (1.0 + 8.0 / step);
}

float ReadNearMap(ShadowPlace place) {
    const float3 near = place.nearDistance.xyz;
    const float texel = place.band2Texel.w;

    if (place.rule == GXVK_SHADOW_DYNAMIC_BANDS) {
        return MapEdge(near) < SHADOW_MAP_END ? ReadMap(place.maps.x, near, texel, SHADOW_COARSE) : 1.0;
    }

    const float fade = MapFade(near, SHADOW_NEAR_FADE);
    return fade > SHADOW_LEAST_FADE ? lerp(1.0, ReadMap(place.maps.x, near, texel, place.nearDistance.w > SHADOW_FINE_DISTANCE ? SHADOW_COARSE : SHADOW_FINE), fade) : 1.0;
}

float ReadBands(ShadowPlace place) {
    const float texel = place.band2Texel.w;

    if (MapEdge(place.band0Height.xyz) < 1.0) {
        return ReadMap(place.maps.y, place.band0Height.xyz, texel, SHADOW_COARSE);
    }

    if (MapEdge(place.band1Facing.xyz) < 1.0) {
        return ReadMap(place.maps.z, place.band1Facing.xyz, texel, SHADOW_COARSE);
    }

    const float fade = MapFade(place.band2Texel.xyz, SHADOW_FAR_FADE);
    return fade > 0.0 ? lerp(1.0, ReadMap(place.maps.w, place.band2Texel.xyz, texel, SHADOW_COARSE), fade) : 1.0;
}

/// What a shadow leaves of the light, 1 for all of it.
float ShadowLeaves(ShadowPlace place) {
    float lit = lerp(ReadNearMap(place), 1.0, saturate(place.band0Height.w));

    if (place.rule != GXVK_SHADOW_NEAR) {
        lit = min(lit, ReadBands(place));
    }

    // Along the light a map says nothing sure of a surface, which is dark by itself: no shadow there.
    const float away = 1.2 - abs(place.band1Facing.w);
    lit = lerp(lit, 1.0, saturate(away * away * (away * away)));
    return lerp(1.0, lit, SHADOW_STRENGTH);
}
