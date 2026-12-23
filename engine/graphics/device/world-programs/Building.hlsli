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
    /// for GXVK_MATERIAL_METAL.
    [[vk::location(3)]] nointerpolation uint3 textures : TEXTURES;
    /// The first set, then the second.
    [[vk::location(1)]] float4 texcoords : TEXCOORD0;
    /// Where the eye sees something reflected.
    [[vk::location(13)]] float2 reflected : TEXCOORD1;
    /// How much of the first layer is seen. A color of a vertex, so at the centroid.
    [[vk::location(12)]] centroid float layer : LAYER;
};

bool IsBuilding() {
    return kFormula >= GXVK_FORMULA_BUILDINGS_FIRST && kFormula <= GXVK_FORMULA_BUILDINGS_LAST;
}

bool IsReflecting() {
    return kFormula == GXVK_FORMULA_BUILDING_REFLECTION || kFormula == GXVK_FORMULA_BUILDING_LAYERS_REFLECTION;
}

uint TextureCount() {
    switch (kFormula) {
        case GXVK_FORMULA_BUILDING_LAYERS_REFLECTION: return 3;
        case GXVK_FORMULA_BUILDING_TWO_LAYERS:
        case GXVK_FORMULA_BUILDING_REFLECTION:
        case GXVK_FORMULA_BUILDING_BAKED: return 2;
        default: return 1;
    }
}

/// The way from the eye to a point, turned back by the surface: its x and y in the space of the view are where a map of what is
/// around is read, from -1 to 1.
float2 Reflect(ViewGpu view, float3 position, float3 normal) {
    const float3 way = SafeNormalize(mul(view.toView, float4(position, 1.0)));
    const float3 facing = mul((float3x3)view.toView, normal);
    return (way - facing * (2.0 * dot(way, facing))).xy;
}

/// The light a vertex between inside and outside receives.
/// @param outside  how much of it comes from outside
LightGpu LightBetween(LightGpu light, LightGpu inside, float outside) {
    light.ambient = lerp(inside.ambient, light.ambient, outside);
    light.sunColor *= outside;
    return light;
}

/// What a formula reads. The others are left as they are: a number less for each vertex.
SurfacePlace FindSurface(MaterialGpu material, float2 texcoord0, float2 texcoord1, float layer) {
    SurfacePlace place = (SurfacePlace)0;
    place.texcoords = float4(texcoord0, texcoord1);
    place.layer = layer;

    for (uint i = 0; i < 3; i++) {
        if (i < TextureCount()) {
            place.textures[i] = GetTextureSlots(material.textures[i]) & ~SLOTS_FLAG;
        }
    }

    place.textures.x |= material.flags & GXVK_MATERIAL_SOLID ? SLOTS_FLAG : 0;
    place.textures.y |= material.flags & GXVK_MATERIAL_METAL ? SLOTS_FLAG : 0;
    return place;
}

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

        default: break;
    }

    if (IsBuilding() && (place.textures.x & SLOTS_FLAG)) {
        surface.alpha = 1.0;
    }

    return surface;
}
