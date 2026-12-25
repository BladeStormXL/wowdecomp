// The shadow a surface of the world receives from the maps of a ShadowGpu, as the programs of the game compute it. After
// Tables.hlsli.
//
// The near map holds what moves around the player, and three bands, each wider than the one before, hold the rest. The nearest
// band that covers a point answers for it; past the last one nothing is in shadow.
//
// With GXVK_SHADOW_FITTED the maps are fitted to what the camera sees instead, and each holds all that casts on its part of the
// view. A map answers for the points up to its distance along the view, the last part of it mixed with the next map, and the last
// map fades out near its edges: nowhere does the shadow change at a line.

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

// The fitted maps.

/// A point is moved along the normal of its surface before it is looked up, by this and by this share of its distance along the
/// view: a lit slope then stays out of its own shadow whatever the size of a texel there.
static const float FITTED_NORMAL_MOVE = 0.1;
static const float FITTED_NORMAL_MOVE_BY_DISTANCE = 0.01;
/// Two maps are mixed from this share of the distance of the nearer one on.
static const float FITTED_MIX_FROM = 0.78;
/// The next map is mixed in only where the point is this far inside it, a map going from -1 to 1.
static const float FITTED_MIX_MARGIN = 0.02;
/// The last map fades out over this much before its edges, a map going from -1 to 1.
static const float FITTED_FADE = 0.2;
/// A soft edge reads points in a disc as wide in yards in every map (ShadowGpu::softByDistance), never less than the plain
/// read goes, which is one texel on both axes.
static const float FITTED_PLAIN_TEXELS = 1.41421356;
/// The disc, of radius 1: the outer four first, a quarter of a turn apart nearly, then the rest from the outside in.
static const uint FITTED_OUTER_POINTS = 4;
static const uint FITTED_POINTS = 16;
static const float2 FITTED_DISC[FITTED_POINTS] = {
    float2(-0.8538, -0.4898), float2(0.9118, -0.2022), float2(-0.5326, 0.7887), float2(-0.1164, -0.8762),
    float2(0.6574, 0.5068), float2(-0.7697, 0.1136), float2(0.4609, -0.6061), float2(0.0685, 0.6853),
    float2(-0.5026, -0.3605), float2(0.5547, -0.0495), float2(-0.2984, 0.3661), float2(-0.0171, -0.3948),
    float2(0.2161, 0.2196), float2(-0.2209, 0.0052), float2(0.0810, -0.0885), float2(0.0, 0.0),
};
/// In ShadowPlace::ruleInside.x: the rule, how many maps there are, the soft edge, the mixing, and the number of the ShadowGpu.
static const uint FITTED_RULE_BITS = 0xFF;
static const uint FITTED_COUNT_SHIFT = 8;
static const uint FITTED_COUNT_BITS = 0x7;
static const uint FITTED_SOFT = 0x800;
static const uint FITTED_MIX = 0x1000;
static const uint FITTED_NUMBER_SHIFT = 16;

/// Where a surface is in the maps: what the vertices give to the pixels.
struct ShadowPlace {
    /// In the near map, and the distance along the view in w.
    [[vk::location(5)]] float4 nearDistance : SHADOW0;
    /// In the bands. In w: the height over ShadowGpu::cutoff, that of inside once it knows (BetweenShadows), how much the surface faces
    /// the light, and the size of a texel.
    [[vk::location(6)]] float4 band0Height : SHADOW1;
    [[vk::location(7)]] float4 band1Facing : SHADOW2;
    [[vk::location(8)]] float4 band2Texel : SHADOW3;
    /// The slots of the four maps, packed as those of a stage (Interface.h).
    [[vk::location(9)]] nointerpolation uint4 maps : SHADOW4;
    /// GXVK_SHADOW_*, then the slots of the near map of inside, for a surface between inside and outside.
    [[vk::location(10)]] nointerpolation uint2 ruleInside : SHADOW5;
    /// The alpha a pixel needs, not rounded to 8 bits.
    [[vk::location(11)]] nointerpolation float alphaTest : SHADOW6;

};

/// @param number  of a ShadowGpu, 0 for no shadow
/// @param normal  of length 1
ShadowPlace FindShadow(uint number, float3 position, float3 normal, float distance) {
    ShadowPlace place = (ShadowPlace)0;

    if (number != 0) {
        const ShadowGpu shadow = GetShadow(number);
        const bool fitted = shadow.rule == GXVK_SHADOW_FITTED;
        const float4 from = float4(fitted ? position + normal * (FITTED_NORMAL_MOVE + FITTED_NORMAL_MOVE_BY_DISTANCE * distance) : position, 1.0);
        place.nearDistance = float4(mul(shadow.toMap[0], from), distance);
        place.band0Height = float4(mul(shadow.toMap[1], from), dot(shadow.cutoff, from));
        place.band1Facing = float4(mul(shadow.toMap[2], from), dot(shadow.mapDirection, normal));
        place.band2Texel = float4(mul(shadow.toMap[3], from), shadow.texelSize);
        place.maps = uint4(GetTextureSlots(shadow.maps[0]), GetTextureSlots(shadow.maps[1]), GetTextureSlots(shadow.maps[2]), GetTextureSlots(shadow.maps[3]));
        place.ruleInside.x = fitted ? shadow.rule | shadow.fitted << FITTED_COUNT_SHIFT | number << FITTED_NUMBER_SHIFT : shadow.rule;

        if (fitted) {
            // The distances are in the plane: nothing is cut by a height.
            place.band0Height.w = 0.0;
        }
    }

    return place;
}

/// The shadow of a vertex between inside and outside. The maps of outside hold the walls and the roof, which would darken the whole
/// room: inside, only what moves gives a shadow. Both near maps are drawn from the same place.
/// @param inside  the number of a ShadowGpu of the rule GXVK_SHADOW_NEAR, 0 for no shadow
ShadowPlace BetweenShadows(ShadowPlace place, uint inside, float3 position) {
    if (inside != 0) {
        const ShadowGpu shadow = GetShadow(inside);
        place.band0Height.w = dot(shadow.cutoff, float4(position, 1.0));
        place.ruleInside.y = GetTextureSlots(shadow.maps[0]);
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
    const uint image = ImageOf(map);
    const uint filter = SamplerOf(map);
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

/// @param map  the slots of the one of outside or of inside
float ReadNearMap(ShadowPlace place, uint map, uint rule) {
    const float3 near = place.nearDistance.xyz;
    const float texel = place.band2Texel.w;

    if (rule == GXVK_SHADOW_DYNAMIC_BANDS) {
        return MapEdge(near) < SHADOW_MAP_END ? ReadMap(map, near, texel, SHADOW_COARSE) : 1.0;
    }

    const float fade = MapFade(near, SHADOW_NEAR_FADE);
    return fade > SHADOW_LEAST_FADE ? lerp(1.0, ReadMap(map, near, texel, place.nearDistance.w > SHADOW_FINE_DISTANCE ? SHADOW_COARSE : SHADOW_FINE), fade) : 1.0;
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

/// One comparison of a fitted map, which is a depth texture.
float CompareFitted(uint map, float2 at, float depth) {
    return g_images[NonUniformResourceIndex(ImageOf(map))].SampleCmpLevelZero(g_comparisonSamplers[NonUniformResourceIndex(SamplerOf(map))], at, depth);
}

/**
 * The share of the light that passes at a point of a fitted map.
 *
 * @param disc   the radius of the disc of a soft edge, a map being 1 wide
 * @param soft   many points in a disc. Where the outer ones and the middle agree, all lit or all dark, the others would too
 */
float ReadFittedMap(uint map, float disc, float3 place, float texel, bool soft) {
    const float2 middle = place.xy * 0.5 + 0.5;

    if (!soft) {
        const float reach = texel;
        return (CompareFitted(map, middle, place.z) + CompareFitted(map, middle + float2(reach, reach), place.z) + CompareFitted(map, middle + float2(-reach, reach), place.z)
            + CompareFitted(map, middle + float2(reach, -reach), place.z) + CompareFitted(map, middle + float2(-reach, -reach), place.z)) * 0.2;
    }

    const float reach = max(disc, FITTED_PLAIN_TEXELS * texel);
    float sum = CompareFitted(map, middle, place.z);

    for (uint i = 0; i < FITTED_OUTER_POINTS; i++) {
        sum += CompareFitted(map, middle + FITTED_DISC[i] * reach, place.z);
    }

    [branch] if (sum <= 0.0 || sum >= FITTED_OUTER_POINTS + 1.0) {
        return saturate(sum);
    }

    for (uint j = FITTED_OUTER_POINTS; j + 1 < FITTED_POINTS; j++) {
        sum += CompareFitted(map, middle + FITTED_DISC[j] * reach, place.z);
    }

    return sum / FITTED_POINTS;
}

/// The shadow of the fitted maps: see the top of this file.
float ReadFitted(ShadowPlace place) {
    const uint packed = place.ruleInside.x;
    const ShadowGpu shadow = GetShadow(packed >> FITTED_NUMBER_SHIFT);
    const float4 splits = shadow.cutoff;
    const uint count = (packed >> FITTED_COUNT_SHIFT) & FITTED_COUNT_BITS;
    const bool soft = (packed & FITTED_SOFT) != 0;
    const float distance = place.nearDistance.w;
    const float texel = place.band2Texel.w;
    const float3 places[4] = { place.nearDistance.xyz, place.band0Height.xyz, place.band1Facing.xyz, place.band2Texel.xyz };
    uint index = 0;

    while (index + 1 < count && distance > splits[index]) {
        index++;
    }

    // As wide in yards whichever map is read. A map goes from -1 to 1, and its first row has what a yard is of that.
    const float yards = max(shadow.softLeast, shadow.softByDistance * distance);
    float lit = ReadFittedMap(place.maps[index], yards * 0.5 * length(shadow.toMap[index][0].xyz), places[index], texel, soft);

    if (index + 1 == count) {
        const float fade = saturate((1.0 - MapEdge(places[index])) / FITTED_FADE);
        return lerp(1.0, lit, fade);
    }

    const float from = splits[index] * FITTED_MIX_FROM;

    // The next map holds the nearer parts of the view too, but for a view much narrower than the game's.
    [branch] if ((packed & FITTED_MIX) != 0 && distance > from && MapEdge(places[index + 1]) < 1.0 - FITTED_MIX_MARGIN) {
        const float next = ReadFittedMap(place.maps[index + 1], yards * 0.5 * length(shadow.toMap[index + 1][0].xyz), places[index + 1], texel, soft);
        lit = lerp(lit, next, saturate((distance - from) / (splits[index] - from)));
    }

    return lit;
}

/// The share of what casts the shadows that arrives, 0 in the middle of one.
/// @param outside  how much of the light comes from outside, read for the newer buildings alone
float ShadowShare(ShadowPlace place, float outside) {
    const uint rule = place.ruleInside.x & FITTED_RULE_BITS;
    const float cut = saturate(place.band0Height.w);
    float lit = 1.0;

    [branch] if (!IsBuilding() || outside > 0.0) {
        [branch] if (rule == GXVK_SHADOW_FITTED) {
            lit = ReadFitted(place);
        } else {
            lit = ReadNearMap(place, place.maps.x, rule);
            lit = rule == GXVK_SHADOW_NEAR ? lerp(lit, 1.0, cut) : min(lit, ReadBands(place));
        }
    }

    [branch] if (IsBuilding() && outside < 1.0) {
        lit = lerp(lerp(ReadNearMap(place, place.ruleInside.y, GXVK_SHADOW_NEAR), 1.0, cut), lit, saturate(outside));
    }

    // Along the light a map says nothing sure of a surface, which is dark by itself: no shadow there.
    const float away = 1.2 - abs(place.band1Facing.w);
    return lerp(lit, 1.0, saturate(away * away * (away * away)));
}

/// What a shadow leaves of the light, 1 for all of it.
float ShadowLeaves(ShadowPlace place, float outside) {
    return lerp(1.0, ShadowShare(place, outside), SHADOW_STRENGTH);
}
