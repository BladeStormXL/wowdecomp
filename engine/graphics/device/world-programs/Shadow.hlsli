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
/// A soft edge reads points in a disc as wide in yards in every map (ShadowGpu::softRadius), never less than the plain read goes,
/// which is one texel on both axes.
static const float FITTED_PLAIN_TEXELS = 1.41421356;
/// The points of the disc, and those of one wider than this many texels.
static const uint FITTED_POINTS = 16;
static const uint FITTED_WIDE_POINTS = 32;
static const float FITTED_WIDE_TEXELS = 5.0;
/// Of these, the outer ones that are read first, with the one in the middle. Where they agree, all lit or all dark, the others are taken
/// to agree too: true of what casts over three texels or more; a thinner thing, a twig or a rope, may lose a speck of its shadow.
static const uint FITTED_OUTER_POINTS = 5;
/// Each point of the disc is this angle further than the one before: they never fall in lines.
static const float FITTED_GOLDEN_ANGLE = 2.39996323;
/// The surface goes on around the point as it is at the point, and the points of the disc are read at its depth there. A surface
/// steeper than this, in yards along the light for each yard across it, is dark by itself.
static const float FITTED_MOST_SLOPE = 4.0;
/// No surface is that flat: a point further out is read this much nearer to the light, in yards for each yard.
static const float FITTED_ROUNDNESS = 0.05;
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
    /// the light, and the size of a texel. With fitted maps the last is the depth along the light, in yards from that of the camera.
    [[vk::location(6)]] float4 band0Height : SHADOW1;
    [[vk::location(7)]] float4 band1Facing : SHADOW2;
    [[vk::location(8)]] float4 band2Texel : SHADOW3;
    /// The slots of the four maps, packed as those of a stage (Interface.h).
    [[vk::location(9)]] nointerpolation uint4 maps : SHADOW4;
    /// GXVK_SHADOW_*, then the number of the ShadowGpu of inside, for a surface between inside and outside.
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
            // The depth in a map starts thousands of yards away: too coarse to tell how a surface leans.
            place.band2Texel.w = dot(shadow.toMap[0][2].xyz, from.xyz) / length(shadow.toMap[0][2].xyz);
        }
    }

    return place;
}

/// The shadow of a vertex between inside and outside. The maps of outside hold the walls and the roof, which would darken the whole
/// room: inside, only what moves gives a shadow.
/// @param inside  the number of a ShadowGpu of the rule GXVK_SHADOW_NEAR, 0 for no shadow
ShadowPlace BetweenShadows(ShadowPlace place, uint inside, float3 position) {
    if (inside != 0) {
        const ShadowGpu shadow = GetShadow(inside);
        place.band0Height.w = dot(shadow.cutoff, float4(position, 1.0));
        place.ruleInside.y = inside;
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

/// @param map   the slots of the one of outside or of inside
/// @param near  the place in it
float ReadNearMap(ShadowPlace place, uint map, float3 near, float texel, uint rule) {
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

/// The share of the light that passes at a point of a fitted map, from the texels around it alone.
float ReadPlainly(uint map, float3 place, float texel) {
    const float2 middle = place.xy * 0.5 + 0.5;
    return (CompareFitted(map, middle, place.z) + CompareFitted(map, middle + float2(texel, texel), place.z) + CompareFitted(map, middle + float2(-texel, texel), place.z)
        + CompareFitted(map, middle + float2(texel, -texel), place.z) + CompareFitted(map, middle + float2(-texel, -texel), place.z)) * 0.2;
}

/// A fitted map as one pixel reads it.
struct FittedMap {
    uint slots;
    float3 place;
    float texel;
    /// Of the map and of its depth, in a yard.
    float across;
    float along;
    /// How the surface leans: in depth, for each unit of the map.
    float2 slope;

    /// The depth of the surface at a point of the disc.
    float DepthAt(float2 offset) {
        return place.z + dot(slope, offset) - FITTED_ROUNDNESS * length(offset) * along / across;
    }
};

/// How the place in the first map, from -1 to 1, and the depth in yards change from a pixel to the next.
struct FittedSteps {
    float3 across;
    float3 down;
};

/// How a surface leans: the depth along the light in yards, for each yard across it, along both axes of the maps.
///
/// The maps have the same axes, but for one kept from frame to frame, drawn along the light of a moment ago. The two lights are
/// 0.0003 apart, and never more than 0.01: at the end of the disc of a soft edge that moves the depth by less than 0.01 yards on
/// a slope of one in one, which FITTED_ROUNDNESS covers.
/// @param acrossFirst  the first row of what leads to the first map
float2 FindLean(FittedSteps steps, float3 acrossFirst) {
    // Two steps on the screen give two steps in the map, and what the depth does on each: the slope that gives both.
    const float yard = length(acrossFirst);
    const float2 first = steps.across.xy / yard;
    const float2 second = steps.down.xy / yard;
    const float area = first.x * second.y - first.y * second.x;
    const float2 slope = area != 0.0 ? float2(steps.across.z * second.y - steps.down.z * first.y, steps.down.z * first.x - steps.across.z * second.x) / area : float2(0.0, 0.0);
    return slope * (FITTED_MOST_SLOPE / max(FITTED_MOST_SLOPE, length(slope)));
}

/// @param number  of the ShadowGpu
/// @param lean    see FindLean
FittedMap FindFittedMap(uint number, uint index, uint slots, float3 place, float texel, float2 lean) {
    // Read where they are: a copy of all four, to take one of them, costs more than the shadow.
    const float3 across = GetTables().shadows.Get().at[number].toMap[index][0].xyz;
    const float3 along = GetTables().shadows.Get().at[number].toMap[index][2].xyz;
    FittedMap map;
    map.slots = slots;
    map.place = place;
    map.texel = texel;
    map.across = 0.5 * length(across);
    map.along = length(along);
    map.slope = lean * (map.along / map.across);
    return map;
}

/// The sum of the light at some points of a disc, which go from the middle out, each for as much of the disc.
/// @param from, to  the first point, and the one after the last
/// @param count     how many the whole disc has
float SumDisc(FittedMap map, float reach, uint from, uint to, uint count) {
    const float2 middle = map.place.xy * 0.5 + 0.5;
    float2 turn;
    sincos(FITTED_GOLDEN_ANGLE, turn.y, turn.x);
    float2 way;
    sincos(FITTED_GOLDEN_ANGLE * from, way.y, way.x);
    float sum = 0.0;

    for (uint i = from; i < to; i++) {
        const float2 offset = way * (sqrt((i + 0.5) / count) * reach);
        sum += CompareFitted(map.slots, middle + offset, map.DepthAt(offset));
        way = float2(way.x * turn.x - way.y * turn.y, way.x * turn.y + way.y * turn.x);
    }

    return sum;
}

/// The share of the light that passes at a point of a fitted map, from the points of a disc.
/// @param yards  the radius of the disc
float ReadDisc(FittedMap map, float yards) {
    const float reach = max(yards * map.across, FITTED_PLAIN_TEXELS * map.texel);
    const uint count = reach > FITTED_WIDE_TEXELS * map.texel ? FITTED_WIDE_POINTS : FITTED_POINTS;
    const uint outer = count - FITTED_OUTER_POINTS;
    float sum = SumDisc(map, reach, 0, 1, count) + SumDisc(map, reach, outer, count, count);

    [branch] if (sum <= 0.0 || sum >= FITTED_OUTER_POINTS + 1.0) {
        return saturate(sum);
    }

    return (sum + SumDisc(map, reach, 1, outer, count)) / count;
}

/// Not in a branch that pixels beside each other do not all take.
FittedSteps FindFittedSteps(ShadowPlace place) {
    const float3 first = float3(place.nearDistance.xy, place.band2Texel.w);
    FittedSteps steps;
    steps.across = ddx(first);
    steps.down = ddy(first);
    return steps;
}

/// The place of a surface in a fitted map.
float3 PlaceInMap(ShadowPlace place, uint index) {
    return index == 0 ? place.nearDistance.xyz : index == 1 ? place.band0Height.xyz : index == 2 ? place.band1Facing.xyz : place.band2Texel.xyz;
}

/// The shadow of the fitted maps: see the top of this file.
float ReadFitted(ShadowPlace place, FittedSteps steps) {
    const uint packed = place.ruleInside.x;
    const uint number = packed >> FITTED_NUMBER_SHIFT;
    const ShadowGpu shadow = GetShadow(number);
    const float4 splits = shadow.cutoff;
    const uint count = (packed >> FITTED_COUNT_SHIFT) & FITTED_COUNT_BITS;
    const bool soft = (packed & FITTED_SOFT) != 0;
    const float distance = place.nearDistance.w;
    const float texel = shadow.texelSize;
    uint index = 0;
    float3 at = PlaceInMap(place, 0);

    // A map kept from another view may not hold the place.
    while (index + 1 < count && (distance > splits[index] || MapEdge(at) >= 1.0)) {
        index++;
        at = PlaceInMap(place, index);
    }

    [branch] if (MapEdge(at) >= 1.0) {
        return 1.0;
    }

    float2 lean = float2(0.0, 0.0);
    float lit;

    [branch] if (soft) {
        lean = FindLean(steps, shadow.toMap[0][0].xyz);
        lit = ReadDisc(FindFittedMap(number, index, place.maps[index], at, texel, lean), shadow.softRadius);
    } else {
        lit = ReadPlainly(place.maps[index], at, texel);
    }

    if (index + 1 == count) {
        const float fade = saturate((1.0 - MapEdge(at)) / FITTED_FADE);
        return lerp(1.0, lit, fade);
    }

    const float from = splits[index] * FITTED_MIX_FROM;
    const uint after = index + 1;
    const float3 atNext = PlaceInMap(place, after);

    // The next map holds the nearer parts of the view too, but for a view much narrower than the game's.
    [branch] if ((packed & FITTED_MIX) != 0 && distance > from && MapEdge(atNext) < 1.0 - FITTED_MIX_MARGIN) {
        float next;

        [branch] if (soft) {
            next = ReadDisc(FindFittedMap(number, after, place.maps[after], atNext, texel, lean), shadow.softRadius);
        } else {
            next = ReadPlainly(place.maps[after], atNext, texel);
        }

        lit = lerp(lit, next, saturate((distance - from) / (splits[index] - from)));
    }

    return lit;
}

/// The share of what casts the shadows that arrives, 0 in the middle of one.
/// @param outside  how much of the light comes from outside, read for the newer buildings alone
float ShadowShare(ShadowPlace place, float outside) {
    const uint rule = place.ruleInside.x & FITTED_RULE_BITS;
    const float cut = saturate(place.band0Height.w);
    const FittedSteps steps = FindFittedSteps(place);
    // Along the light a map says nothing sure of a surface, which is dark by itself: no shadow there.
    const float away = 1.2 - abs(place.band1Facing.w);
    float lit = 1.0;

    [branch] if (away >= 1.0) {
        return 1.0;
    }

    [branch] if (!IsBuilding() || outside > 0.0) {
        [branch] if (rule == GXVK_SHADOW_FITTED) {
            lit = ReadFitted(place, steps);
        } else {
            lit = ReadNearMap(place, place.maps.x, place.nearDistance.xyz, place.band2Texel.w, rule);
            lit = rule == GXVK_SHADOW_NEAR ? lerp(lit, 1.0, cut) : min(lit, ReadBands(place));
        }
    }

    [branch] if (IsBuilding() && outside < 1.0) {
        float within = 1.0;

        [branch] if (place.ruleInside.y != 0) {
            const ShadowGpu inside = GetShadow(place.ruleInside.y);
            const float3 near = inside.fitted ? mul(inside.toMap[1], float4(place.nearDistance.xyz, 1.0)) : place.nearDistance.xyz;
            within = ReadNearMap(place, GetTextureSlots(inside.maps[0]), near, inside.texelSize, GXVK_SHADOW_NEAR);
        }

        lit = lerp(lerp(within, 1.0, cut), lit, saturate(outside));
    }

    return lerp(lit, 1.0, saturate(away * away * (away * away)));
}

/// What a shadow leaves of the light, 1 for all of it.
float ShadowLeaves(ShadowPlace place, float outside) {
    return lerp(1.0, ShadowShare(place, outside), SHADOW_STRENGTH);
}
