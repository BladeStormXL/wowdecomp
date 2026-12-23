// The programs the world is drawn with, from the records of Records.h. A pipeline is made for one formula (Formulas.h) and one
// vertex format: they are constants, and what the others need is left out.

#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/Records.h"

[[vk::push_constant]] WorldPush g_push;

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Shadow.hlsli"

[[vk::constant_id(GXVK_WORLD_CONSTANT_FORMULA)]] const uint kFormula = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_INPUTS)]] const uint kInputs = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_SHADOW)]] const uint kShadow = 0;

struct VertexInput {
    [[vk::location(GXVK_INPUT_POSITION)]] float3 position : POSITION;
    [[vk::location(GXVK_INPUT_NORMAL)]] float3 normal : NORMAL;
    [[vk::location(GXVK_INPUT_COLOR0)]] float4 color : COLOR0;
    [[vk::location(GXVK_INPUT_TEXCOORD0)]] float2 texcoord : TEXCOORD0;
    uint instance : SV_InstanceID;
};

struct Varyings {
    // 18: Invariant. The passes over one surface have to give the same depth.
    [[vk::ext_decorate(18)]] precise float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float2 texcoord : TEXCOORD0;
    [[vk::location(2)]] float fog : FOG;
    // What the pixels of a triangle share is read from the tables once a vertex, not once a pixel.
    [[vk::location(3)]] nointerpolation uint2 texture0 : TEXTURE0;
    /// In w, the alpha a pixel needs.
    [[vk::location(4)]] nointerpolation float4 fogColorAlphaTest : FOGCOLOR;
    ShadowPlace shadow;
};

bool HasInput(uint location) {
    return (kInputs & (1u << location)) != 0;
}

Varyings WorldVs(VertexInput input) {
    const InstanceGpu instance = GetInstance(input.instance);
    const ObjectGpu object = GetObject(instance.object);
    const ViewGpu view = GetView();
    const LightGpu light = GetLight(instance.light);
    const MaterialGpu material = GetMaterial(instance.material);
    const float3 position = mul(object.toWorld, float4(input.position, 1.0));
    const float4 color = HasInput(GXVK_INPUT_COLOR0) ? input.color : float4(1.0, 1.0, 1.0, 1.0);
    const float4 tint = UnpackColor(object.color);
    const float3 normal = SafeNormalize(mul((float3x3)object.toWorld, input.normal));
    const float distance = dot(view.toView[2], float4(position, 1.0));

    Varyings output;
    output.position = mul(float4(position, 1.0), view.viewProjection);
    output.position.y = -output.position.y;
    output.texcoord = input.texcoord;
    output.fog = FogFactor(light, distance);
    output.texture0 = GetTextureSlots(material.textures[0]);
    output.fogColorAlphaTest = float4(light.fogColor, material.alphaTest * (material.flags & GXVK_MATERIAL_CUTOUT ? tint.a : 1.0));
    output.shadow = FindShadow(kShadow ? light.shadow : 0, position, normal, distance);
    output.color = color * tint;

    if (light.rule != GXVK_LIGHT_NONE) {
        const float3 received = LightReceived(light, position, normal) * tint.rgb;
        const float3 given = GetParameter(instance.parameters).rgb;
        output.color.rgb = saturate((light.rule == GXVK_LIGHT_ADDED ? received * (127.0 / 255.0) + color.rgb : received * color.rgb) + given);
    }

    return output;
}

float4 WorldPs(Varyings input) : SV_Target {
    float4 color = SampleSlots(input.texture0, input.texcoord) * input.color;

    const bool receivesShadow = kShadow && input.shadow.rule != 0;
    const float needed = input.fogColorAlphaTest.w;
    // The game leaves the test to the hardware, which makes it on the 8 bits of the target, with a limit cut to 8 bits. But where
    // there is a shadow the program makes it itself, on the whole values. A limit that is a whole number stays one.
    const bool passes = receivesShadow ? color.a >= needed : round(saturate(color.a) * 255.0) >= floor(needed * 255.0 + 0.001);

    if (!passes) {
        discard;
    }

    // The light the surface gives by itself is darkened too.
    [branch] if (receivesShadow) {
        color.rgb *= ShadowLeaves(input.shadow);
    }

    return float4(lerp(input.fogColorAlphaTest.rgb, color.rgb * 2.0, input.fog), color.a);
}
