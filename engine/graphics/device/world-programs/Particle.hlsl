// The programs the particles are drawn with (GXVK_FORMULA_PARTICLES): a draw has no vertex, and each of its instances is an
// emitter.

#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/Records.h"

[[vk::push_constant]] WorldPush g_push;

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Particle.hlsli"

[[vk::constant_id(GXVK_WORLD_CONSTANT_ALPHA_TEST)]] const uint kAlphaTest = 0;

/// Those of g_images that have three dimensions.
[[vk::binding(0, 0)]] Texture3D g_volumes[];

struct Varyings {
    float4 position : SV_Position;
    /// At the centroid, as the game's: at the middle of a pixel that a quad only touches, the light would be one from outside of it.
    [[vk::location(0)]] centroid float4 color : COLOR0;
    [[vk::location(1)]] float2 texcoord : TEXCOORD0;
    [[vk::location(2)]] float fog : FOG;
    // The same for all of an emitter, and packed: each number that goes to a pixel costs it more than the work to take it apart.
    [[vk::location(3)]] nointerpolation uint texture0 : TEXTURE0;
    /// Eight bits each: the fog's color, red in the low ones, and the alpha a pixel needs.
    [[vk::location(4)]] nointerpolation uint fogColorAlphaTest : FOGCOLOR;
    /// How much of its alpha hides what is below: all or nothing. Only the joined program looks at it.
    [[vk::location(5)]] nointerpolation float hides : HIDES;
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

/// What the lit fog between the eye and a place adds, and in alpha what it takes of what is there. Nothing without one.
float4 GetLitFog(ViewGpu view, float3 place) {
    if (view.fogFarEnd <= 0.0 || place.z <= 0.0) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    const float4 onScreen = mul(float4(place, 1.0), view.viewProjection);
    const float2 across = onScreen.xy / onScreen.w * float2(0.5, -0.5) + 0.5;
    return g_volumes[view.fogGrid].SampleLevel(g_samplers[view.fogSampler], float3(across, pow(saturate(place.z / view.fogFarEnd), 1.0 / 3.0)), 0.0);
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
    float3 fogColor = GetFogColor(fog, light);

    if (fog != GXVK_PARTICLES_FOG_NONE) {
        // Both fogs as one: what is left of the colour, and one colour for all that lies over it. A blend that has no colour of the fog
        // takes none of the lit one either. The same for the whole particle, for its triangles to have one colour.
        const float4 lit = GetLitFog(view, corner.middle);
        const float left = output.fog * (1.0 - lit.a);

        if (fog == GXVK_PARTICLES_FOG_LIGHT && lit.a > 0.0) {
            const float before = FogFactor(light, corner.middle.z);
            fogColor = (fogColor * (1.0 - before) * (1.0 - lit.a) + lit.rgb) / max(1.0 - before * (1.0 - lit.a), 1e-4);
        }

        output.fog = left;
    }

    output.fogColorAlphaTest = PackColor(float4(fogColor, 0.0)) | emitter.alphaTest << 24;
    output.hides = (emitter.flags & GXVK_PARTICLES_ADDS) != 0 ? 0.0 : 1.0;

    if ((emitter.flags & GXVK_PARTICLES_LIT) != 0) {
        // A quad has no side the light comes from: all are lit as the ground is, by what is above.
        output.color.rgb *= LightReceived(light, corner.position, SafeNormalize(GetColumn(view.toView, 2)));
    }

    return output;
}

float4 GetPixel(Varyings input) {
    const float4 color = SampleSlots(input.texture0, input.texcoord) * input.color;

    // As the test of the hardware was: on the 8 bits the target has.
    if (kAlphaTest && round(saturate(color.a) * 255.0) < float(input.fogColorAlphaTest >> 24)) {
        discard;
    }

    return float4(lerp(UnpackColor(input.fogColorAlphaTest).rgb, color.rgb, input.fog), color.a);
}

float4 ParticlePs(Varyings input) : SV_Target {
    return GetPixel(input);
}

struct Sources {
    [[vk::location(0), vk::index(0)]] float4 color : SV_Target0;
    /// What the blend takes from what is below. The colour is not multiplied by its alpha here instead: the card would then round
    /// the product before it adds it, and many layers would drift from what they are in two draws.
    [[vk::location(0), vk::index(1)]] float4 hidden : SV_Target1;
};

/// GXVK_FORMULA_PARTICLES_JOINED.
Sources ParticleJoinedPs(Varyings input) {
    Sources output;
    output.color = GetPixel(input);
    const float hidden = output.color.a * input.hides;
    output.hidden = float4(hidden, hidden, hidden, hidden);
    return output;
}
