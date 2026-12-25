// The programs the world is drawn with, from the records of Records.h. A pipeline is made for one formula (Formulas.h) and one
// vertex format: they are constants, and what the others need is left out.
//
// A location is no constant: what a program takes from the vertices and gives to the pixels is there for all its formulas. So the
// few that read a second stream of vertices are compiled apart, with WORLD_TWO_STREAMS, and cost the others nothing.
#ifndef WORLD_TWO_STREAMS
#define WORLD_TWO_STREAMS 0
#endif
//
// WORLD_DEPTH_NORMALS has the same draws written into the prepass of the passes over the screen: the place of a vertex is found the
// same way, and the pixels give their distance along the view and their normal in place of a colour.
#ifndef WORLD_DEPTH_NORMALS
#define WORLD_DEPTH_NORMALS 0
#endif

#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/Records.h"

[[vk::push_constant]] WorldPush g_push;

[[vk::constant_id(GXVK_WORLD_CONSTANT_FORMULA)]] const uint kFormula = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_INPUTS)]] const uint kInputs = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_SHADOW)]] const uint kShadow = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_ALPHA_TEST)]] const uint kAlphaTest = 0;

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Building.hlsli"
#include "engine/graphics/device/world-programs/Shadow.hlsli"

struct VertexInput {
    [[vk::location(GXVK_INPUT_POSITION)]] float3 position : POSITION;
    [[vk::location(GXVK_INPUT_NORMAL)]] float3 normal : NORMAL;
    [[vk::location(GXVK_INPUT_COLOR0)]] float4 color : COLOR0;
    [[vk::location(GXVK_INPUT_COLOR0 + 1)]] float4 color1 : COLOR1;
    [[vk::location(GXVK_INPUT_TEXCOORD0)]] float2 texcoord0 : TEXCOORD0;
    [[vk::location(GXVK_INPUT_TEXCOORD0 + 1)]] float2 texcoord1 : TEXCOORD1;
#if WORLD_TWO_STREAMS
    // The second stream, a BuildingLayersVertex.
    [[vk::location(GXVK_INPUT_TEXCOORD0 + 2)]] float2 texcoord2 : TEXCOORD2;
    [[vk::location(GXVK_INPUT_TEXCOORD0 + 3)]] float2 texcoord3 : TEXCOORD3;
    [[vk::location(GXVK_INPUT_LAYERS)]] float4 layers : TEXCOORD4;
#endif
    uint instance : SV_InstanceID;
};

struct Varyings {
    // 18: Invariant. The passes over one surface have to give the same depth.
    [[vk::ext_decorate(18)]] precise float4 position : SV_Position;
    /// At the centroid, as the game has every color. At the centre of a pixel the triangle only touches, with several samples, it would
    /// be a light from outside of the triangle, often far too bright.
    [[vk::location(0)]] centroid float4 color : COLOR0;
    /// What is left of a color in the fog, and how much of the light comes from outside: 1 but between the two.
#if WORLD_TWO_STREAMS
    /// Then where the eye sees something reflected.
    [[vk::location(2)]] float4 fogOutside : FOG;
#else
    [[vk::location(2)]] float2 fogOutside : FOG;
#endif
    // What the pixels of a triangle share is read from the tables once a vertex, not once a pixel. It is packed: each number that
    // goes to a pixel costs it more than the work to take it apart.
    SurfacePlace surface;
    /// Eight bits each: the fog's color, red in the low ones, and the alpha a pixel needs. Then the color of the fog of inside.
    [[vk::location(4)]] nointerpolation uint2 fogColors : FOGCOLOR;
    ShadowPlace shadow;
#if WORLD_DEPTH_NORMALS
    /// The normal in view space, and the distance along the view.
    [[vk::location(14)]] float4 normalDistance : NORMALDISTANCE;
#endif
};

bool HasInput(uint location) {
    return (kInputs & (1u << location)) != 0;
}

Varyings WorldVs(VertexInput input) {
    const InstanceGpu instance = GetInstance(input.instance);
    const ObjectGpu object = GetObject(instance.object);
    const ViewGpu view = GetView();
    LightGpu light = GetLight(instance.light);
    const MaterialGpu material = GetMaterial(instance.material);
    const float3 position = mul(object.toWorld, float4(input.position, 1.0));
    float4 color = HasInput(GXVK_INPUT_COLOR0) ? input.color : IsBuilding() ? float4(0.0, 0.0, 0.0, 1.0) : float4(1.0, 1.0, 1.0, 1.0);
    const float4 tint = UnpackColor(object.color);
    const float3 normal = SafeNormalize(mul((float3x3)object.toWorld, input.normal));
    const float distance = dot(view.toView[2], float4(position, 1.0));

    Varyings output;
    output.position = mul(float4(position, 1.0), view.viewProjection);
    output.position.y = -output.position.y;
    output.fogOutside.x = FogFactor(light, distance);
    output.fogOutside.y = 1.0;
    output.surface = FindSurface(material, input.texcoord0, input.texcoord1, HasInput(GXVK_INPUT_COLOR0 + 1) ? input.color1.a : GXVK_LAYER_WITHOUT_COLOR);
    // The game rounds the limit to 8 bits (CShaderEffect::SetAlphaRef).
    const float alphaTest = material.alphaTest * (material.flags & GXVK_MATERIAL_CUTOUT ? tint.a : 1.0);
    output.fogColors = PackColor(float4(light.fogColor, alphaTest));
    output.shadow = FindShadow(kShadow ? light.shadow : 0, position, normal, distance);
    output.shadow.alphaTest = alphaTest;

#if WORLD_TWO_STREAMS
    output.surface.moreTexcoords = float4(input.texcoord2, input.texcoord3);
    output.fogOutside.zw = float2(0.0, 0.0);

    if (kFormula == GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS) {
        output.surface.textures.x = instance.material;
        output.surface.layers = input.layers;
        output.fogOutside.zw = FindSphere(Reflect(view, position, normal));
    }
#else
    if (IsReflecting()) {
        // Read from -1 to 1.
        output.surface.reflected = Reflect(view, position, normal).xy;
    } else if (IsReflectingSphere()) {
        output.surface.reflected = FindSphere(Reflect(view, position, normal));
    }
#endif

    if (IsBuilding()) {
        if (light.rule == GXVK_LIGHT_BETWEEN) {
            const LightGpu inside = GetLight(light.inside);
            output.shadow = BetweenShadows(output.shadow, kShadow ? inside.shadow : 0, position);
            output.fogColors.y = PackColor(float4(inside.fogColor, 1.0));
            output.fogOutside.y = color.a;
            light = LightBetween(light, inside, color.a);
        }

        color.a = 1.0;
    }

#if WORLD_DEPTH_NORMALS
    // Without a normal the surface looks at the eye.
    output.normalDistance.xyz = HasInput(GXVK_INPUT_NORMAL) ? float3(dot(view.toView[0].xyz, normal), dot(view.toView[1].xyz, normal), dot(view.toView[2].xyz, normal)) : float3(0.0, 0.0, -1.0);
    output.normalDistance.w = distance;
#endif

    output.color = color * tint;

    if (light.rule != GXVK_LIGHT_NONE) {
        const float3 received = LightReceived(light, position, normal) * tint.rgb;
        const float3 given = GetParameter(instance.parameters).rgb;
        float3 sum = light.rule >= GXVK_LIGHT_ADDED ? received * (127.0 / 255.0) + color.rgb : received * color.rgb;

        if (IsBuilding() && HasInput(GXVK_INPUT_COLOR0 + 1)) {
            sum = WithLamps(sum, input.color1.rgb * tint.rgb);
        }

        output.color.rgb = saturate(sum + given);
    }

    return output;
}

#if WORLD_DEPTH_NORMALS

struct DepthNormals {
    /// Red: the distance along the view.
    float4 distance : SV_Target0;
    /// The normal in view space, from 0 to 1, and how much of the light comes from outside.
    float4 normal : SV_Target1;
};

DepthNormals WorldDepthPs(Varyings input) {
    // Cut out where the colours are, with the same numbers.
    if (kAlphaTest) {
#if WORLD_TWO_STREAMS
        const Surface surface = GetSurface(input.surface, input.fogOutside.zw);
#else
        const Surface surface = GetSurface(input.surface);
#endif
        const float alpha = surface.alpha * input.color.a;
        const bool receivesShadow = kShadow && input.shadow.ruleInside.x != 0;
        const bool passes = receivesShadow ? alpha >= input.shadow.alphaTest : round(saturate(alpha) * 255.0) >= float(input.fogColors.x >> 24);

        if (!passes) {
            discard;
        }
    }

    DepthNormals output;
    output.distance = float4(input.normalDistance.w, 0.0, 0.0, 0.0);
    output.normal = float4(SafeNormalize(input.normalDistance.xyz) * 0.5 + 0.5, saturate(input.fogOutside.y));
    return output;
}

#endif

float4 WorldPs(Varyings input) : SV_Target {
#if WORLD_TWO_STREAMS
    const Surface surface = GetSurface(input.surface, input.fogOutside.zw);
#else
    const Surface surface = GetSurface(input.surface);
#endif
    float4 color = float4(surface.color * (input.color.rgb + surface.baked), surface.alpha * input.color.a);
    const bool receivesShadow = kShadow && input.shadow.ruleInside.x != 0;
    float3 fogColor = UnpackColor(input.fogColors.x).rgb;

    if (IsBuilding()) {
        fogColor = lerp(UnpackColor(input.fogColors.y).rgb, fogColor, saturate(input.fogOutside.y));
    }

    // A program that may leave a pixel out has the card write the depth late, whatever it does: so not where nothing is tested.
    if (kAlphaTest) {
        // The game leaves the test to the hardware, which makes it on the 8 bits of the target. But where there is a shadow the
        // program makes it itself, on the whole values.
        const bool passes = receivesShadow ? color.a >= input.shadow.alphaTest : round(saturate(color.a) * 255.0) >= float(input.fogColors.x >> 24);

        if (!passes) {
            discard;
        }
    }

    // The light the surface gives by itself is darkened too.
    [branch] if (receivesShadow) {
        color.rgb *= ShadowLeaves(input.shadow, input.fogOutside.y);
    }

    return float4(lerp(fogColor, color.rgb * 2.0 + surface.glow, input.fogOutside.x), color.a);
}
