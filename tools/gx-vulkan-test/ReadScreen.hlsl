// Shows on the ground what its programs would read in the pictures of the screen (GroundLighting.cpp).
#include "engine/graphics/device/world-programs/GroundRecords.h"

[[vk::binding(0, 0)]] Texture2D g_images[];
[[vk::binding(1, 0)]] SamplerState g_samplers[];
[[vk::binding(GXVK_PIXEL_RECORDS_BINDING, GXVK_RECORDS_SET)]] StructuredBuffer<GroundRecordGpu> g_records;

/// @return the shadow in red, the lamps in green, and half of what the mask leaves of the ambient light in blue
float4 ReadScreenPs(float4 position : SV_Position, [[vk::location(0)]] nointerpolation uint record : RECORD) : SV_Target {
    const uint size = g_records[record].layers.Get().spare;
    const float2 at = position.xy / float2(size & 0xFFFF, size >> 16);
    const SamplerState clamps = g_samplers[NonUniformResourceIndex(g_records[record].samplers[1])];
    const float2 mask = g_images[NonUniformResourceIndex(g_records[record].images[1])].Sample(clamps, at).rg;
    const float lamps = g_images[NonUniformResourceIndex(g_records[record].images[2])].Sample(clamps, at).r;
    return float4(mask.r, lamps, mask.g * 0.5, 1.0);
}
