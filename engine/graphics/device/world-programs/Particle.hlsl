// The programs the particles are drawn with (GXVK_FORMULA_PARTICLES): a draw has no vertex, and each of its instances is an
// emitter.

#include "engine/graphics/device/world-programs/Records.h"

[[vk::push_constant]] WorldPush g_push;

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Particle.hlsli"

struct Varyings {
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float2 texcoord : TEXCOORD0;
    [[vk::location(2)]] float fog : FOG;
    // The same for all of an emitter.
    [[vk::location(3)]] nointerpolation uint2 texture0 : TEXTURE0;
    /// In w, the alpha a pixel needs, 0 to 255.
    [[vk::location(4)]] nointerpolation float4 fogColorAlphaTest : FOGCOLOR;
    /// GXVK_PARTICLES_*.
    [[vk::location(5)]] nointerpolation uint flags : FLAGS;
};

/// The fog of a blend hides what it covers: of an added colour, nothing is left.
float3 GetFogColor(uint kind, LightGpu light) {
    switch (kind) {
        case GXVK_PARTICLES_FOG_LIGHT: return light.fogColor;
        case GXVK_PARTICLES_FOG_WHITE: return float3(1.0, 1.0, 1.0);
        case GXVK_PARTICLES_FOG_GRAY: return float3(128.0, 128.0, 128.0) / 255.0;
        default: return float3(0.0, 0.0, 0.0);
    }
}

Varyings ParticleVs(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const ParticleEmitterGpu emitter = GetParticleEmitter(instance);
    const ParticleCorner corner = GetParticleCorner(emitter, vertex);
    const LightGpu light = GetLight(emitter.light);
    const ViewGpu view = GetView();
    const uint fog = (emitter.flags >> GXVK_PARTICLES_FOG_SHIFT) & GXVK_PARTICLES_FOG_MASK;

    Varyings output;
    output.position = mul(float4(corner.position, 1.0), view.viewProjection);
    output.position.y = -output.position.y;
    output.color = corner.color;
    output.texcoord = corner.texcoord;
    output.fog = fog != GXVK_PARTICLES_FOG_NONE ? FogFactor(light, corner.position.z) : 1.0;
    output.texture0 = GetTextureSlots(emitter.texture);
    output.fogColorAlphaTest = float4(GetFogColor(fog, light), emitter.alphaTest);
    output.flags = emitter.flags;

    if ((emitter.flags & GXVK_PARTICLES_LIT) != 0) {
        // A quad has no side the light comes from: all are lit as the ground is, by what is above.
        output.color.rgb *= LightReceived(light, corner.position, SafeNormalize(GetColumn(view.toView, 2)));
    }

    return output;
}

float4 ParticlePs(Varyings input) : SV_Target {
    const float4 color = SampleSlots(input.texture0, input.texcoord) * input.color;

    // As the test of the hardware was: on the 8 bits the target has.
    if (round(saturate(color.a) * 255.0) < input.fogColorAlphaTest.w) {
        discard;
    }

    const float4 fogged = float4(lerp(input.fogColorAlphaTest.rgb, color.rgb, input.fog), color.a);
    return (input.flags & GXVK_PARTICLES_PREMULTIPLIED) != 0 ? fogged * fogged.a : fogged;
}
