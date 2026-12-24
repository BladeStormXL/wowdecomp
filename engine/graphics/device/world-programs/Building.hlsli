// What the surfaces of the newer buildings are made of, for each formula (Formulas.h). After Tables.hlsli and Light.hlsli.

/// The factors of a surface whose light is in a texture. They are fitted: nothing of the game that can be read has them.
static const float BAKED_COLOR = 0.875;
static const float BAKED_LIGHT = 1.38;

/// A bit of a stage's word that is free here, since no texture of a surface is compared: a flag of the material goes with it.
#define SLOTS_FLAG GXVK_STAGE_COMPARE

struct Surface {
    /// Times the light.
    float3 color;
    /// Added to the light: it was made in advance.
    float3 baked;
    /// Added to what is lit, and out of the reach of shadows.
    float3 glow;
    float alpha;
};

/// What the pixels of a surface take from its vertices.
struct SurfacePlace {
    /// The slots of three textures, packed as those of a stage. In the first with SLOTS_FLAG for GXVK_MATERIAL_SOLID, in the second
    /// for GXVK_MATERIAL_METAL, in the third for GXVK_MATERIAL_BACK_BY_THIRD. For GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS, which has nine,
    /// the number of the material alone.
    [[vk::location(3)]] nointerpolation uint3 textures : TEXTURES;
    /// The first set, then the second.
    [[vk::location(1)]] float4 texcoords : TEXCOORD0;
#if WORLD_TWO_STREAMS
    /// The third, then the fourth. What is reflected goes with the fog: no location is left for it.
    [[vk::location(13)]] float4 moreTexcoords : TEXCOORD1;
    /// The weights of the layers, or in x how much of the first is seen. A color of a vertex, so at the centroid.
    [[vk::location(12)]] centroid float4 layers : LAYER;
#else
    /// Where the eye sees something reflected.
    [[vk::location(13)]] float2 reflected : TEXCOORD1;
    /// How much of the first layer is seen. A color of a vertex, so at the centroid.
    [[vk::location(12)]] centroid float layer : LAYER;
#endif
};

bool IsBuilding() {
    return kFormula >= GXVK_FORMULA_BUILDINGS_FIRST && kFormula <= GXVK_FORMULA_BUILDINGS_LAST;
}

bool IsReflecting() {
    return kFormula == GXVK_FORMULA_BUILDING_REFLECTION || kFormula == GXVK_FORMULA_BUILDING_LAYERS_REFLECTION;
}

bool IsReflectingSphere() {
    return kFormula == GXVK_FORMULA_BUILDING_GLOW_SPHERE || kFormula == GXVK_FORMULA_BUILDING_LAYERS_SPHERE || kFormula == GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS;
}

/// The slots that go to the pixels.
uint TextureCount() {
    switch (kFormula) {
        case GXVK_FORMULA_BUILDING_LAYERS_REFLECTION:
        case GXVK_FORMULA_BUILDING_GLOW_SPHERE:
        case GXVK_FORMULA_BUILDING_LAYERS_SPHERE:
        case GXVK_FORMULA_BUILDING_LAYERS_TINTED: return 3;
        case GXVK_FORMULA_BUILDING_TWO_LAYERS:
        case GXVK_FORMULA_BUILDING_REFLECTION:
        case GXVK_FORMULA_BUILDING_BAKED:
        case GXVK_FORMULA_BUILDING_GLOW:
        case GXVK_FORMULA_BUILDING_LAYERS_GLOW:
        case GXVK_FORMULA_BUILDING_LAYERS_DOUBLED: return 2;
        case GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS: return 0;
        default: return 1;
    }
}

/// The way from the eye to a point, turned back by the surface, in the space of the view: x to the right, y up, z away from the eye.
float3 Reflect(ViewGpu view, float3 position, float3 normal) {
    const float3 way = SafeNormalize(mul(view.toView, float4(position, 1.0)));
    const float3 facing = mul((float3x3)view.toView, normal);
    return way - facing * (2.0 * dot(way, facing));
}

/// Where a map of what is around is read, from 0 to 1. In its middle is what is behind the eye, and all of its edge is what is
/// straight ahead: a surface never shows that one.
float2 FindSphere(float3 reflected) {
    return SafeNormalize(float3(-reflected.xy, 1.0 - reflected.z)).xy * 0.5 + 0.5;
}

/// The light a vertex between inside and outside receives.
/// @param outside  how much of it comes from outside
LightGpu LightBetween(LightGpu light, LightGpu inside, float outside) {
    light.ambient = lerp(inside.ambient, light.ambient, outside);
    light.sunColor *= outside;
    return light;
}

/// The light of a vertex with that of the lamps of its building: the root of the sum of the squares, so that a lamp shows in the dark
/// and hardly does where it is bright already. Without lamps nothing changes, to the last bit. The client says the same in WithLamps
/// of BuildingLights.h.
/// @param lamps  what they give, half of what it is on the screen as the light is
float3 WithLamps(float3 light, float3 lamps) {
    return select(lamps > 0.0, sqrt(light * light + lamps * lamps), light);
}

/// What a formula reads. The others are left as they are: a number less for each vertex.
/// @param layer  how much of the first layer is seen
SurfacePlace FindSurface(MaterialGpu material, float2 texcoord0, float2 texcoord1, float layer) {
    SurfacePlace place = (SurfacePlace)0;
    place.texcoords = float4(texcoord0, texcoord1);
#if WORLD_TWO_STREAMS
    place.layers.x = layer;
#else
    place.layer = layer;
#endif

    for (uint i = 0; i < 3; i++) {
        if (i < TextureCount()) {
            place.textures[i] = GetTextureSlots(material.textures[i]) & ~SLOTS_FLAG;
        }
    }

    place.textures.x |= material.flags & GXVK_MATERIAL_SOLID ? SLOTS_FLAG : 0;
    place.textures.y |= material.flags & GXVK_MATERIAL_METAL ? SLOTS_FLAG : 0;
#if WORLD_TWO_STREAMS
    place.textures.z |= material.flags & GXVK_MATERIAL_BACK_BY_THIRD ? SLOTS_FLAG : 0;
#endif
    return place;
}

#if WORLD_TWO_STREAMS

/// A height below this one counts as this: where none is high, the weights alone say what is seen.
static const float LEAST_HEIGHT = 0.004;

/// @param word  of a record, 0 for a texture that is missing: it is nothing, and not the white one
float4 SampleWord(uint word, float2 coordinates) {
    float4 texel = float4(0.0, 0.0, 0.0, 0.0);

    [branch] if (word & GXVK_TEXTURE_NUMBER_MASK) {
        texel = SampleSlots(GetTextureSlots(word), coordinates);
    }

    return texel;
}

/// GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS. A pixel looks its textures up by itself: nine more numbers from the vertices would be more
/// than the weakest card has to take.
Surface GetHeightLayers(MaterialGpu material, SurfacePlace place, float2 reflected) {
    const float2 texcoords[GXVK_BUILDING_LAYERS] = { place.texcoords.xy, place.texcoords.zw, place.moreTexcoords.xy, place.moreTexcoords.zw };
    const float4 weights = float4(place.layers.rgb, 1.0 - saturate(place.layers.r + place.layers.g + place.layers.b));
    float4 shares;
    float4 mixed = float4(0.0, 0.0, 0.0, 0.0);
    uint i;

    [unroll] for (i = 0; i < GXVK_BUILDING_LAYERS; i++) {
        const float weight = material.textures[i] & GXVK_TEXTURE_NUMBER_MASK ? weights[i] : 0.0;
        shares[i] = weight * max(SampleWord(material.textures[GXVK_BUILDING_HEIGHTS + i], texcoords[i]).a, LEAST_HEIGHT);
    }

    // Those that are far below the highest one go under it.
    const float highest = max(max(shares.x, shares.y), max(shares.z, shares.w));
    shares *= 1.0 - saturate(highest - shares);
    // The vertices may give all their weight to layers that are missing.
    shares /= max(dot(shares, float4(1.0, 1.0, 1.0, 1.0)), 1.0e-6);

    [unroll] for (i = 0; i < GXVK_BUILDING_LAYERS; i++) {
        mixed += SampleWord(material.textures[i], texcoords[i]) * shares[i];
    }

    Surface surface;
    surface.color = lerp(mixed.rgb, material.colors[0].rgb, place.layers.a);
    surface.baked = float3(0.0, 0.0, 0.0);
    surface.glow = mixed.rgb * mixed.a * SampleWord(material.textures[GXVK_BUILDING_REFLECTED], reflected).rgb;
    surface.alpha = 1.0;
    return surface;
}

/// @param reflected  where the eye sees something reflected
Surface GetSurface(SurfacePlace place, float2 reflected) {
    if (kFormula == GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS) {
        return GetHeightLayers(GetMaterial(place.textures.x), place, reflected);
    }

    const float4 first = SampleSlots(place.textures.x, place.texcoords.xy);
    const float4 second = SampleSlots(place.textures.y, place.texcoords.zw);
    const float4 third = SampleSlots(place.textures.z, place.moreTexcoords.xy);
    const float back = place.textures.z & SLOTS_FLAG ? third.a : place.layers.x;
    const float3 mixed = lerp(lerp(first.rgb, second.rgb, second.a), first.rgb, back);
    Surface surface = { mixed * third.rgb * 2.0, float3(0.0, 0.0, 0.0), float3(0.0, 0.0, 0.0), first.a };

    if (place.textures.x & SLOTS_FLAG) {
        surface.alpha = 1.0;
    }

    return surface;
}

#else

Surface GetSurface(SurfacePlace place) {
    const float4 first = SampleSlots(place.textures.x, place.texcoords.xy);
    Surface surface = { first.rgb, float3(0.0, 0.0, 0.0), float3(0.0, 0.0, 0.0), first.a };

    switch (kFormula) {
        case GXVK_FORMULA_BUILDING_TWO_LAYERS: {
            const float4 mixed = lerp(SampleSlots(place.textures.y, place.texcoords.zw), first, place.layer);
            surface.color = mixed.rgb;
            surface.alpha = mixed.a;
            break;
        }

        case GXVK_FORMULA_BUILDING_REFLECTION: {
            const float3 around = SampleSlots(place.textures.y, place.reflected).rgb * first.a;
            surface.glow = place.textures.y & SLOTS_FLAG ? around * first.rgb : around;
            break;
        }

        case GXVK_FORMULA_BUILDING_LAYERS_REFLECTION: {
            const float4 mixed = lerp(SampleSlots(place.textures.y, place.texcoords.zw), first, place.layer);
            surface.color = mixed.rgb;
            surface.glow = mixed.rgb * mixed.a * SampleSlots(place.textures.z, place.reflected).rgb;
            break;
        }

        case GXVK_FORMULA_BUILDING_BAKED: {
            surface.color = first.rgb * BAKED_COLOR;
            surface.baked = SampleSlots(place.textures.y, place.texcoords.xy).rgb * BAKED_LIGHT;
            break;
        }

        case GXVK_FORMULA_BUILDING_GLOW: {
            const float4 glow = SampleSlots(place.textures.y, place.texcoords.zw);
            surface.glow = glow.rgb * (glow.a * place.layer);
            break;
        }

        case GXVK_FORMULA_BUILDING_GLOW_SPHERE: {
            const float4 glow = SampleSlots(place.textures.z, place.texcoords.zw);
            surface.glow = first.rgb * first.a * SampleSlots(place.textures.y, place.reflected).rgb + glow.rgb * (glow.a * place.layer);
            break;
        }

        case GXVK_FORMULA_BUILDING_LAYERS_GLOW: {
            const float4 second = SampleSlots(place.textures.y, place.texcoords.zw);
            surface.color = lerp(second.rgb * (1.0 - second.a), first.rgb, place.layer);
            surface.glow = second.rgb * (second.a * (1.0 - place.layer));
            break;
        }

        case GXVK_FORMULA_BUILDING_LAYERS_DOUBLED: {
            surface.color = lerp(first.rgb, first.rgb * SampleSlots(place.textures.y, place.texcoords.zw).rgb * 2.0, place.layer);
            break;
        }

        case GXVK_FORMULA_BUILDING_LAYERS_SPHERE: {
            const float4 over = SampleSlots(place.textures.z, place.texcoords.zw);
            const float3 shining = first.rgb * SampleSlots(place.textures.y, place.reflected).rgb * 2.0;
            surface.color = lerp(lerp(shining, over.rgb, saturate(over.a * place.layer)), first.rgb, first.a);
            break;
        }

        default: break;
    }

    if (IsBuilding() && (place.textures.x & SLOTS_FLAG)) {
        surface.alpha = 1.0;
    }

    return surface;
}

#endif
