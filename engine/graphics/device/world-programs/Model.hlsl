// The programs the models are drawn with (GXVK_FORMULA_MODELS_FIRST to GXVK_FORMULA_MODELS_LAST): creatures, doodads, and all else that
// has bones. They compute what the programs of the game do, from records: a draw may have many models, each with its own bones, colors,
// light and textures.
//
// MODEL_DEPTH_NORMALS has the same draws written into the prepass of the passes over the screen: the place of a vertex is found the
// same way, and the pixels give their distance along the view and their normal in place of a colour.

#ifndef MODEL_DEPTH_NORMALS
#define MODEL_DEPTH_NORMALS 0
#endif

#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/Records.h"

[[vk::push_constant]] WorldPush g_push;

[[vk::constant_id(GXVK_WORLD_CONSTANT_FORMULA)]] const uint kFormula = GXVK_FORMULA_MODELS_FIRST;
[[vk::constant_id(GXVK_WORLD_CONSTANT_INPUTS)]] const uint kInputs = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_SHADOW)]] const uint kShadow = 0;
[[vk::constant_id(GXVK_WORLD_CONSTANT_ALPHA_TEST)]] const uint kAlphaTest = 0;

/// For Shadow.hlsli: a model is lit either as outside or as inside, never as something between the two.
bool IsBuilding() {
    return false;
}

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Shadow.hlsli"

/// GxVBF_PBNT2.
struct ModelVertex {
    [[vk::location(GXVK_INPUT_POSITION)]] float3 position : POSITION;
    [[vk::location(GXVK_INPUT_BLENDWEIGHT)]] float4 weights : BLENDWEIGHT;
    /// Whole numbers.
    [[vk::location(GXVK_INPUT_BLENDINDICES)]] float4 bones : BLENDINDICES;
    [[vk::location(GXVK_INPUT_NORMAL)]] float3 normal : NORMAL;
    [[vk::location(GXVK_INPUT_TEXCOORD0)]] float2 texcoord0 : TEXCOORD0;
    [[vk::location(GXVK_INPUT_TEXCOORD0 + 1)]] float2 texcoord1 : TEXCOORD1;
    uint instance : SV_InstanceID;
};

struct ModelVaryings {
    // 18: Invariant. The passes over one surface have to give the same depth. Not precise: the translated programs are not, and what
    // the card may do with the sums has to be the same for both.
    [[vk::ext_decorate(18)]] float4 position : SV_Position;
    /// At the centroid, as the game has every color: at the centre of a pixel the triangle only touches, it would be one from outside of it.
    [[vk::location(0)]] centroid float4 color : COLOR0;
    /// Those of the first texture, then of the second.
    [[vk::location(1)]] float4 texcoords : TEXCOORD0;
    [[vk::location(2)]] float fog : FOG;
    // The same for a whole triangle, and packed: each number that goes to a pixel costs it more than the work to take it apart.
    [[vk::location(3)]] nointerpolation uint2 textures : TEXTURES;
    /// Eight bits each: the fog's color, red in the low ones, and the alpha a pixel needs.
    [[vk::location(4)]] nointerpolation uint fogColorAlphaTest : FOGCOLOR;
    ShadowPlace shadow;
#if MODEL_DEPTH_NORMALS
    /// The normal in view space, and the distance along the view.
    [[vk::location(14)]] float4 normalDistance : NORMALDISTANCE;
#endif
};

/// The fewer a vertex reads, the faster it is, and most models have one bone and one set of coordinates.
bool HasInput(uint location) {
    return (kInputs & (1u << location)) != 0;
}

bool HasSecondTexture() {
    return kFormula >= GXVK_FORMULA_MODELS_TWO_TEXTURES;
}

/// The dot products of the game's programs, one for each number. A layer of a model may be drawn with one of those over another drawn
/// with ours, and only pixels of the same depth pass: the closer the two programs are, the less a card has to tell them apart.
float3 FindPosition(float3x4 bone, float3 position) {
    const float4 given = float4(position, 1.0);
    return float3(dot(bone[0], given), dot(bone[1], given), dot(bone[2], given));
}

/// As FindPosition. The columns of viewProjection are what the game has in its registers.
float4 Project(float4x4 viewProjection, float3 position) {
    const float4 given = float4(position, 1.0);
    return float4(dot(viewProjection._m00_m10_m20_m30, given), -dot(viewProjection._m01_m11_m21_m31, given), dot(viewProjection._m02_m12_m22_m32, given), dot(viewProjection._m03_m13_m23_m33, given));
}

/// The first bone of the object where the vertices name none, the one they name first where they have no weights, else the mix of four.
float3x4 FindBone(uint firstBone, float4 weights, float4 numbers) {
    if (!HasInput(GXVK_INPUT_BLENDINDICES)) {
        return GetBone(firstBone);
    }

    const uint4 bones = firstBone + uint4(numbers);

    if (!HasInput(GXVK_INPUT_BLENDWEIGHT)) {
        return GetBone(bones.x);
    }

    const float3x4 first = GetBone(bones.x);
    const float3x4 second = GetBone(bones.y);
    const float3x4 third = GetBone(bones.z);
    const float3x4 fourth = GetBone(bones.w);
    float3x4 mixed;

    // The sums of the game's programs, in their order.
    [unroll] for (uint row = 0; row < 3; row++) {
        mixed[row] = second[row] * weights.y;
        mixed[row] = first[row] * weights.x + mixed[row];
        mixed[row] = third[row] * weights.z + mixed[row];
        mixed[row] = fourth[row] * weights.w + mixed[row];
    }

    return mixed;
}

/// The coordinates of a texture.
/// @param choice  GXVK_MODEL_COORDINATES_*, in the low bits
/// @param given   those of the vertex
/// @param row     of the parameters, the first of its matrix; read and gone past only where it has one
float2 FindCoordinates(uint choice, float2 given, float2 sphere, inout uint row) {
    if (choice & GXVK_MODEL_COORDINATES_SPHERE) {
        return sphere;
    }

    if (!(choice & GXVK_MODEL_COORDINATES_MOVED)) {
        return given;
    }

    const float3 place = float3(given, 1.0);
    const float2 moved = float2(dot(GetParameter(row).xyw, place), dot(GetParameter(row + 1).xyw, place));
    row += 2;
    return moved;
}

/// The fog of a blend hides what it covers: of an added color, nothing is left.
float3 FindFogColor(uint flags, LightGpu light) {
    switch (flags & GXVK_MODEL_FOG_MASK) {
        case GXVK_MODEL_FOG_BLACK: return float3(0.0, 0.0, 0.0);
        case GXVK_MODEL_FOG_WHITE: return float3(1.0, 1.0, 1.0);
        case GXVK_MODEL_FOG_GRAY: return float3(128.0, 128.0, 128.0) / 255.0;
        default: return light.fogColor;
    }
}

ModelVaryings ModelVs(ModelVertex input) {
    const InstanceGpu instance = GetInstance(input.instance);
    const MaterialGpu material = GetMaterial(instance.material);
    const LightGpu light = GetLight(instance.light);
    const ViewGpu view = GetView();
    const float4 diffuse = GetParameter(instance.parameters);
    const float4 emissive = GetParameter(instance.parameters + 1);
    const float3x4 bone = FindBone(GetObject(instance.object).firstBone, input.weights, input.bones);
    const float3 position = FindPosition(bone, input.position);
    const float3 normal = SafeNormalize(mul((float3x3)bone, input.normal));
    const float distance = dot(view.toView[2], float4(position, 1.0));

    ModelVaryings output;
    output.position = Project(view.viewProjection, position);

    const float3 received = material.flags & GXVK_MODEL_UNLIT ? float3(1.0, 1.0, 1.0) : LightReceived(light, position, normal);
    output.color = saturate(float4(diffuse.rgb * received + emissive.rgb, diffuse.a));

    const uint coordinates = material.flags >> GXVK_MODEL_COORDINATES_SHIFT;
    const uint secondCoordinates = coordinates >> GXVK_MODEL_COORDINATES_BITS;
    float2 sphere = float2(0.0, 0.0);

    [branch] if ((coordinates | secondCoordinates) & GXVK_MODEL_COORDINATES_SPHERE) {
        sphere = FindSphere(Reflect(view, position, normal));
    }

    // The last texture has the second ones: the only one, or the second.
    const float2 last = HasInput(GXVK_INPUT_TEXCOORD0 + 1) ? input.texcoord1 : input.texcoord0;
    uint row = instance.parameters + GXVK_MODEL_ROWS;
    output.texcoords = float4(FindCoordinates(coordinates, HasSecondTexture() ? input.texcoord0 : last, sphere, row), 0.0, 0.0);
    output.textures = uint2(GetTextureSlots(material.textures[0], GXVK_BLACK_SLOT), 0);

    if (HasSecondTexture()) {
        output.texcoords.zw = FindCoordinates(secondCoordinates, last, sphere, row);
        output.textures.y = GetTextureSlots(material.textures[1], GXVK_BLACK_SLOT);
    }

    output.fog = (material.flags & GXVK_MODEL_FOG_MASK) == GXVK_MODEL_FOG_NONE ? 1.0 : FogFactor(light, distance);
    // The game rounds the limit to 8 bits (CShaderEffect::SetAlphaRef).
    output.fogColorAlphaTest = PackColor(float4(FindFogColor(material.flags, light), emissive.a));
    output.shadow = FindShadow(kShadow && !(material.flags & GXVK_MODEL_SHADOWLESS) ? light.shadow : 0, position, normal, distance);
    output.shadow.alphaTest = emissive.a;
#if MODEL_DEPTH_NORMALS
    output.normalDistance = float4(dot(view.toView[0].xyz, normal), dot(view.toView[1].xyz, normal), dot(view.toView[2].xyz, normal), distance);
#endif
    return output;
}

/// What the textures make of the color of the vertices: lit * color + added, the alpha too.
struct Combined {
    float4 lit;
    float4 added;
};

/// @param second  nothing, where the formula has one texture
Combined Combine(float4 first, float4 second) {
    const float4 both = first * second;
    Combined result = { first, float4(0.0, 0.0, 0.0, 0.0) };

    switch (kFormula) {
        case GXVK_FORMULA_MODEL_OPAQUE: result.lit.a = 1.0; break;
        case GXVK_FORMULA_MODEL_MOD2X: result.lit = first * 2.0; break;
        case GXVK_FORMULA_MODEL_OPAQUE_OPAQUE: result.lit = float4(both.rgb, 1.0); break;
        case GXVK_FORMULA_MODEL_OPAQUE_MOD: result.lit = float4(both.rgb, second.a); break;
        case GXVK_FORMULA_MODEL_OPAQUE_MOD2X: result.lit = float4(both.rgb, second.a) * 2.0; break;
        case GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA: result.lit = float4(both.rgb * 2.0, 1.0); break;
        case GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA: result.lit = float4(lerp(both.rgb * 2.0, first.rgb, first.a), 1.0); break;
        case GXVK_FORMULA_MODEL_MOD_OPAQUE: result.lit = float4(both.rgb, first.a); break;
        case GXVK_FORMULA_MODEL_MOD_MOD: result.lit = both; break;
        case GXVK_FORMULA_MODEL_MOD_MOD2X: result.lit = both * 2.0; break;
        case GXVK_FORMULA_MODEL_MOD_MOD2X_NA: result.lit = float4(both.rgb * 2.0, first.a); break;
        case GXVK_FORMULA_MODEL_MOD2X_MOD2X: result.lit = both * 4.0; break;
        case GXVK_FORMULA_MODEL_OPAQUE_ADD:
            result.lit.a = 1.0;
            result.added = second;
            break;
        case GXVK_FORMULA_MODEL_OPAQUE_ADD_NA:
            result.lit.a = 1.0;
            result.added.rgb = second.rgb;
            break;
        case GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA:
            result.lit.a = 1.0;
            result.added.rgb = second.rgb * second.a;
            break;
        case GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA: result.lit = float4(first.rgb + second.rgb * (second.a * (1.0 - first.a)), 1.0); break;
        case GXVK_FORMULA_MODEL_MOD_ADD: result.added = second; break;
        case GXVK_FORMULA_MODEL_MOD_ADD_NA: result.added.rgb = second.rgb; break;
        case GXVK_FORMULA_MODEL_ADD_MOD:
            result.lit = second;
            result.added = both;
            break;
        // GXVK_FORMULA_MODEL_MOD.
        default: break;
    }

    return result;
}

#if MODEL_DEPTH_NORMALS

struct DepthNormals {
    /// Red: the distance along the view.
    float4 distance : SV_Target0;
    /// The normal in view space, from 0 to 1, and how much of the light comes from outside.
    float4 normal : SV_Target1;
};

DepthNormals ModelDepthPs(ModelVaryings input) {
    // Cut out where the colours are, with the same numbers.
    if (kAlphaTest) {
        const float4 first = SampleSlots(input.textures.x, input.texcoords.xy);
        const float4 second = HasSecondTexture() ? SampleSlots(input.textures.y, input.texcoords.zw) : float4(0.0, 0.0, 0.0, 0.0);
        const Combined combined = Combine(first, second);
        const float alpha = combined.lit.a * input.color.a + combined.added.a;
        const bool receivesShadow = kShadow && input.shadow.ruleInside.x != 0;
        const bool passes = receivesShadow ? alpha >= input.shadow.alphaTest : round(saturate(alpha) * 255.0) >= float(input.fogColorAlphaTest >> 24);

        if (!passes) {
            discard;
        }
    }

    DepthNormals output;
    output.distance = float4(input.normalDistance.w, 0.0, 0.0, 0.0);
    // A model knows no share of its own: it is lit as outside or as inside, by its light.
    output.normal = float4(SafeNormalize(input.normalDistance.xyz) * 0.5 + 0.5, 1.0);
    return output;
}

#endif

float4 ModelPs(ModelVaryings input) : SV_Target {
    const float4 first = SampleSlots(input.textures.x, input.texcoords.xy);
    const float4 second = HasSecondTexture() ? SampleSlots(input.textures.y, input.texcoords.zw) : float4(0.0, 0.0, 0.0, 0.0);
    const Combined combined = Combine(first, second);
    const float alpha = combined.lit.a * input.color.a + combined.added.a;
    const bool receivesShadow = kShadow && input.shadow.ruleInside.x != 0;
    float3 light = input.color.rgb;

    // A program that may leave a pixel out has the card write the depth late, whatever it does: so not where nothing is tested.
    if (kAlphaTest) {
        // The game leaves the test to the hardware, which makes it on the 8 bits of the target. But where there is a shadow the program
        // makes it itself, on the whole values.
        const bool passes = receivesShadow ? alpha >= input.shadow.alphaTest : round(saturate(alpha) * 255.0) >= float(input.fogColorAlphaTest >> 24);

        if (!passes) {
            discard;
        }
    }

    // Not what a texture adds.
    [branch] if (receivesShadow) {
        light *= ShadowLeaves(input.shadow, 1.0);
    }

    return float4(lerp(UnpackColor(input.fogColorAlphaTest).rgb, combined.lit.rgb * light + combined.added.rgb, input.fog), alpha);
}
