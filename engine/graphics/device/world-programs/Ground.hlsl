// Our programs of the ground of the newer maps: up to eight layers, with the fog and the shadow maps of the other programs of the world.
// Older maps are never drawn by them, so their light is that of the newer client: it is not cut at 1 before the target, and a shadow
// takes the sun alone, and all of it. What they read is in GroundRecords.h.
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

[[vk::push_constant]] GroundPush g_push;

[[vk::constant_id(GXVK_GROUND_CONSTANT_LAYERS)]] const uint kMostLayers = 8;
[[vk::constant_id(GXVK_GROUND_CONSTANT_MIX)]] const uint kMix = GXVK_GROUND_MIX_HEIGHTS;

/// For Shadow.hlsli: the ground is never between inside and outside.
bool IsBuilding() {
    return false;
}

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Shadow.hlsli"

[[vk::binding(GXVK_PIXEL_RECORDS_BINDING, GXVK_RECORDS_SET)]] StructuredBuffer<GroundRecordGpu> g_pixelRecords;
[[vk::binding(GXVK_VERTEX_RECORDS_BINDING, GXVK_RECORDS_SET)]] StructuredBuffer<GroundRecordGpu> g_vertexRecords;

/// The most local lights a chunk receives.
static const uint GROUND_LIGHTS = 3;

struct GroundInput {
    [[vk::location(GXVK_GROUND_POSITION)]] float3 position : POSITION;
    [[vk::location(GXVK_GROUND_NORMAL)]] float3 normal : NORMAL;
    /// From 0 to 1, and doubled in the end: a middle grey changes nothing.
    [[vk::location(GXVK_GROUND_COLOR)]] float4 color : COLOR0;
    [[vk::builtin("DrawIndex")]] uint draw : DRAW;
};

struct GroundVaryings {
    // 18: Invariant. The passes over one surface have to give the same depth.
    [[vk::ext_decorate(18)]] precise float4 position : SV_Position;
    [[vk::location(0)]] nointerpolation uint record : RECORD;
    /// At the centroid as in the other programs of the world; what is left of a color in the fog in w.
    [[vk::location(1)]] centroid float4 colorFog : COLOR0;
    /// Relative to the origin of the ground.
    [[vk::location(2)]] float2 place : PLACE;
    /// As the file has it: the newer client does not make it one long either.
    [[vk::location(3)]] centroid float3 normal : NORMAL;
    /// The light of the lamps.
    [[vk::location(4)]] centroid float3 lamps : COLOR1;
    ShadowPlace shadow;
};

/// The local lights on one point. Of those of the view a chunk receives the nearest to its middle, as the ground of the older maps:
/// with all of them a place with many lamps would be brighter.
/// @param middle  of the box around the chunk: one place for all of its vertices, or those of one triangle would have different lights
float3 LampsReceived(LightGpu light, float3 middle, float3 position, float3 normal) {
    uint nearest[GROUND_LIGHTS] = { 0, 0, 0 };
    float distances[GROUND_LIGHTS] = { 0.0, 0.0, 0.0 };
    const uint count = min(light.localCount, GROUND_LIGHTS);
    uint i;

    for (i = 0; i < light.localCount; i++) {
        const float3 away = GetLocalLight(light.firstLocal + i).position - middle;
        uint number = i;
        float distance = dot(away, away);

        for (uint j = 0; j < count; j++) {
            if (j >= i || distance < distances[j]) {
                const uint otherNumber = nearest[j];
                const float otherDistance = distances[j];
                nearest[j] = number;
                distances[j] = distance;
                number = otherNumber;
                distance = otherDistance;

                if (j >= i) {
                    break;
                }
            }
        }
    }

    float3 sum = float3(0.0, 0.0, 0.0);

    for (i = 0; i < count; i++) {
        sum += LocalLightReceived(GetLocalLight(light.firstLocal + nearest[i]), position, normal);
    }

    return sum;
}

/// The sun and the ambient light on one point. What faces the sun has more of the ambient light too.
/// @param sunShare  what the shadows leave of the sun
float3 SunReceived(LightGpu light, float3 normal, float sunShare) {
    const float facing = dot(-light.sunDirection, normal);
    return light.ambient * (0.7 + 0.4 * (facing * 0.5 + 0.5)) + light.sunColor * (max(facing, 0.0) * sunShare);
}

GroundVaryings GroundVs(GroundInput input) {
    GroundVaryings output;
    output.record = g_push.firstRecord + input.draw;
    const GroundViewGpu ground = g_vertexRecords[output.record].view.Get();
    const ViewGpu view = GetView();
    const LightGpu light = GetLight(ground.light);
    const float3 position = input.position + ground.shift;
    const float3 normal = SafeNormalize(input.normal);
    const float distance = dot(view.toView[2], float4(position, 1.0));
    output.position = mul(float4(position, 1.0), view.viewProjection);
    output.position.y = -output.position.y;
    output.place = input.position.xy;
    output.normal = input.normal;
    output.colorFog = float4(input.color.rgb, FogFactor(light, distance));
    const float3 middle = g_vertexRecords[output.record].placement.Get().corner.xyz - float3(GXVK_GROUND_CHUNK_SIDE * 0.5, GXVK_GROUND_CHUNK_SIDE * 0.5, 0.0) + ground.shift;
    output.lamps = LampsReceived(light, middle, position, normal);
    output.shadow = FindShadow(light.shadow, position, normal, distance);
    // The ground of the older maps has its shadows on slopes along the light too, and at every height.
    output.shadow.band0Height.w = 0.0;
    output.shadow.band1Facing.w = 1.2;
    return output;
}

float4 SampleGround(uint slot, uint filter, float2 coordinates) {
    return g_images[NonUniformResourceIndex(slot)].Sample(g_samplers[NonUniformResourceIndex(filter)], coordinates);
}

/// The part of each layer in the color, by weights that say how much each hides of the ones below.
void MixOver(inout float weights[GXVK_GROUND_LAYERS]) {
    float left = 1.0;

    [unroll] for (int i = GXVK_GROUND_LAYERS - 1; i > 0; i--) {
        weights[i] *= left;
        left -= weights[i];
    }

    weights[0] = left;
}

/// The higher a layer is where it has weight, the more it hides the others.
void MixHeights(inout float weights[GXVK_GROUND_LAYERS], float heights[GXVK_GROUND_LAYERS]) {
    float highest = 0.0;
    float sum = 0.0;
    uint i;

    [unroll] for (i = 0; i < GXVK_GROUND_LAYERS; i++) {
        weights[i] *= heights[i];
        highest = max(highest, weights[i]);
    }

    [unroll] for (i = 0; i < GXVK_GROUND_LAYERS; i++) {
        weights[i] *= 1.0 - saturate(highest - weights[i]);
        sum += weights[i];
    }

    [unroll] for (i = 0; i < GXVK_GROUND_LAYERS; i++) {
        weights[i] /= max(sum, 1e-6);
    }
}

/// Which of four weights are not 0 at a pixel or at one of the three beside it. The four pixels get the same answer, so a picture
/// sampled where it is true has its derivatives.
bool4 ShowBeside(float4 weights) {
    const float4 across = weights + abs(ddx_fine(weights));
    return across + abs(ddy_fine(across)) > 0.0;
}

/// The loops run over all the layers there can be and are unrolled: the layers a chunk does not have weigh nothing, and an array looked
/// up by a number the compiler does not know costs far more than they do.
float4 GroundPs(GroundVaryings input) : SV_Target {
    const GroundLayersGpu block = g_pixelRecords[input.record].layers.Get();
    const GroundPlacementGpu placement = g_pixelRecords[input.record].placement.Get();
    const uint pictures = g_pixelRecords[input.record].images[0];
    const uint repeats = g_pixelRecords[input.record].samplers[0];
    const uint clamps = g_pixelRecords[input.record].samplers[1];

    // From the north west corner: along the columns, then along the rows.
    const float2 across = (placement.corner.yx - input.place.yx) / GXVK_GROUND_CHUNK_SIDE;
    const float4 first = SampleGround(pictures + GXVK_GROUND_WEIGHTS_SLOT, clamps, across);
    float4 second = float4(0.0, 0.0, 0.0, 0.0);

    if (kMostLayers > GXVK_GROUND_LAYERS_PER_SET) {
        second = SampleGround(pictures + GXVK_GROUND_SECOND_SET_SLOT, clamps, across);
    }

    float weights[GXVK_GROUND_LAYERS] = { 0.0, first.r, first.g, first.b, second.a, second.r, second.g, second.b };
    float3 colors[GXVK_GROUND_LAYERS];
    float heights[GXVK_GROUND_LAYERS];
    float sum = 0.0;
    uint i;

    [unroll] for (i = 1; i < GXVK_GROUND_LAYERS; i++) {
        sum += weights[i];
    }

    weights[0] = 1.0 - saturate(sum);

    // Before the choice of what is sampled: the first layer shows between layers that overlap, whatever they add up to.
    if (kMix == GXVK_GROUND_MIX_OVER) {
        MixOver(weights);
    }

    const bool4 firstShow = ShowBeside(float4(weights[0], weights[1], weights[2], weights[3]));
    const bool4 secondShow = ShowBeside(float4(weights[4], weights[5], weights[6], weights[7]));

    [unroll] for (i = 0; i < GXVK_GROUND_LAYERS; i++) {
        const uint set = i / GXVK_GROUND_LAYERS_PER_SET;
        const uint place = i % GXVK_GROUND_LAYERS_PER_SET;
        const uint slot = pictures + set * GXVK_GROUND_SECOND_SET_SLOT + place;
        const float2 shift = i % 2 ? placement.shifts[i / 2].zw : placement.shifts[i / 2].xy;
        const float2 coordinates = across * block.repeats[set][place] + shift;
        const bool exists = i < GXVK_GROUND_LAYERS_PER_SET || kMostLayers > GXVK_GROUND_LAYERS_PER_SET;
        colors[i] = float3(0.0, 0.0, 0.0);
        heights[i] = 1.0;

        // Most of a chunk shows one or two of its layers.
        [branch] if (exists && (set ? secondShow[place] : firstShow[place])) {
            colors[i] = SampleGround(slot + GXVK_GROUND_COLORS_SLOT, repeats, coordinates).rgb;

            if (kMix == GXVK_GROUND_MIX_HEIGHTS) {
                heights[i] = SampleGround(slot + GXVK_GROUND_HEIGHTS_SLOT, repeats, coordinates).a * block.heightScale[set][place] + block.heightOffset[set][place];
            }
        }
    }

    if (kMix != GXVK_GROUND_MIX_OVER) {
        // By the weights alone all heights are the same: the layer with the most weight still hides more than its share.
        MixHeights(weights, heights);
    }

    float3 lit = float3(0.0, 0.0, 0.0);
    float3 bright = float3(0.0, 0.0, 0.0);

    [unroll] for (i = 0; i < GXVK_GROUND_LAYERS; i++) {
        const float3 part = colors[i] * weights[i];

        if ((block.overbright >> i) & 1) {
            bright += part;
        } else {
            lit += part;
        }
    }

    // The darker of the baked shadow and of the maps: none darkens twice.
    float sunShare = block.bakedShadow ? first.a : 1.0;

    [branch] if (input.shadow.ruleInside.x != 0) {
        sunShare = min(sunShare, ShadowShare(input.shadow, 1.0));
    }

    const LightGpu light = GetLight(g_pixelRecords[input.record].view.Get().light);
    // Without a light the pictures are shown as they are.
    const float3 received = light.rule == GXVK_LIGHT_NONE ? float3(1.0, 1.0, 1.0) : SunReceived(light, input.normal, sunShare) + input.lamps;
    const float3 color = (lit * received + bright) * input.colorFog.rgb * 2.0;
    return float4(lerp(light.fogColor, color, input.colorFog.w), 1.0);
}
