#include <algorithm>
#include <array>
#include <cmath>
#include "tools/render-bench/BuildingReference.h"

namespace {

/// Pixels nearer to an edge than this are left out: which of them a triangle covers is the business of the card.
constexpr float EDGE_PIXELS = 1.5f;
/// The light and the vertex colors are half of what they are on the screen.
constexpr float LIGHT_HALF = 127.0f / 255.0f;
/// A shadow takes this much away.
constexpr float SHADOW_STRENGTH = 0.3f;

/** What goes from the vertices to the pixels. */
struct Corner {
    enum VALUE {
        LIGHT_R,
        LIGHT_G,
        LIGHT_B,
        LAYER,
        U0,
        V0,
        U1,
        V1,
        U2,
        V2,
        U3,
        V3,
        REFLECTED_X,
        REFLECTED_Y,
        SPHERE_X,
        SPHERE_Y,
        WEIGHT_R,
        WEIGHT_G,
        WEIGHT_B,
        WEIGHT_A,
        FOG,
        FACING,
        OUTSIDE,
        HEIGHT,
        VALUES,
    };

    /// On the screen, in pixels.
    float x;
    float y;
    float w;
    std::array<float, VALUES> values;
};

struct Texel {
    C3Vector color;
    float alpha;
};

float Dot(const C3Vector& a, const C3Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

C3Vector Times(const C3Vector& a, const C3Vector& b) {
    return C3Vector(a.x * b.x, a.y * b.y, a.z * b.z);
}

float Mix(float a, float b, float t) {
    return a + (b - a) * t;
}

C3Vector Mix(const C3Vector& a, const C3Vector& b, float t) {
    return a + (b - a) * t;
}

Texel Mix(const Texel& a, const Texel& b, float t) {
    return { Mix(a.color, b.color, t), Mix(a.alpha, b.alpha, t) };
}

C3Vector Saturate(const C3Vector& value) {
    return C3Vector(std::clamp(value.x, 0.0f, 1.0f), std::clamp(value.y, 0.0f, 1.0f), std::clamp(value.z, 0.0f, 1.0f));
}

C4Vector Extend(const C3Vector& color, float alpha) {
    C4Vector value;
    value.x = color.x;
    value.y = color.y;
    value.z = color.z;
    value.w = alpha;
    return value;
}

C3Vector Color(const C4Vector& value) {
    return C3Vector(value.x, value.y, value.z);
}

/** A direction of the world in the camera's space. */
C3Vector Turn(const C3Vector& direction, const C44Matrix& view) {
    return direction * view - C3Vector(0.0f, 0.0f, 0.0f) * view;
}

Texel Sample(const ReferenceTexture& texture, float u, float v) {
    if (texture.texels.empty()) {
        return { C3Vector(0.0f, 0.0f, 0.0f), 0.0f };
    }

    const int32_t size = static_cast<int32_t>(texture.size);
    const float x = u * static_cast<float>(size) - 0.5f;
    const float y = v * static_cast<float>(size) - 0.5f;
    const int32_t left = static_cast<int32_t>(floorf(x));
    const int32_t top = static_cast<int32_t>(floorf(y));
    const auto place = [size](int32_t at, bool wrap) { return wrap ? ((at % size) + size) % size : std::clamp(at, 0, size - 1); };
    const auto texel = [&](int32_t column, int32_t row) {
        const C4Vector value(texture.texels[static_cast<size_t>(place(row, texture.wrapV) * size + place(column, texture.wrapU))]);
        return Texel{ Color(value), value.w };
    };
    const float across = x - static_cast<float>(left);
    return Mix(Mix(texel(left, top), texel(left + 1, top), across), Mix(texel(left, top + 1), texel(left + 1, top + 1), across), y - static_cast<float>(top));
}

C3Vector TurnAround(const C3Vector& value, uint32_t axis, float angle) {
    std::array<float, 3> parts = { value.x, value.y, value.z };
    float& first = parts[(axis + 1) % 3];
    float& second = parts[(axis + 2) % 3];
    const float turned = first * cosf(angle) - second * sinf(angle);
    second = first * sinf(angle) + second * cosf(angle);
    first = turned;
    return C3Vector(parts[0], parts[1], parts[2]);
}

/** What a lamp gives a vertex that faces it, 1 for a surface that shows its texture as it is. */
C3Vector LampLight(const ReferenceLamp& lamp, const C3Vector& position) {
    const C3Vector away = position - lamp.position;
    float distance = away.Mag();
    float cone = 1.0f;

    if (lamp.spot) {
        const C3Vector axis = TurnAround(TurnAround(TurnAround(C3Vector(0.0f, 0.0f, 1.0f), 0, lamp.turns.x), 1, lamp.turns.y), 2, lamp.turns.z);
        const float angle = acosf(std::clamp(Dot(away, axis) / distance, -1.0f, 1.0f));
        const float fade = (cosf(angle) - cosf(lamp.outer / 2.0f)) / (cosf(lamp.inner / 2.0f) - cosf(lamp.outer / 2.0f));
        cone = angle >= lamp.outer / 2.0f ? 0.0f : angle <= lamp.inner / 2.0f ? 1.0f : powf(fade, lamp.falloff);
        distance *= cosf(angle);
    }

    const float ramp = 1.0f - std::clamp((distance - lamp.start) / (lamp.end - lamp.start), 0.0f, 1.0f);
    return lamp.color * (lamp.strength * ramp * cone);
}

/** The root of the squares of what all the lamps give a vertex, each less the more the vertex is turned from it. */
C3Vector LampsLight(const ReferenceLight& light, const ReferenceVertex& vertex) {
    C3Vector squares(0.0f, 0.0f, 0.0f);

    for (const ReferenceLamp& lamp : light.lamps) {
        const C3Vector toLamp = lamp.position - vertex.position;
        const C3Vector given = LampLight(lamp, vertex.position);
        squares = squares + Times(given, given) * std::max(Dot(toLamp, vertex.normal) / toLamp.Mag(), 0.0f);
    }

    return C3Vector(sqrtf(squares.x), sqrtf(squares.y), sqrtf(squares.z));
}

/** The light of a vertex, half of what it is on the screen. */
C3Vector ReceiveLight(const ReferenceLight& light, const ReferenceVertex& vertex) {
    if (light.unlit) {
        return Color(vertex.light);
    }

    const float outside = light.between ? vertex.light.w : 1.0f;
    const float facing = std::max(-Dot(light.sunDirection, vertex.normal), 0.0f);
    const C3Vector received = Saturate(Mix(light.ambientInside, light.ambient, outside) + light.sunColor * (outside * facing));
    C3Vector sum = received * LIGHT_HALF + Color(vertex.light);

    if (!light.lamps.empty()) {
        const C3Vector lamps = LampsLight(light, vertex) * 0.5f;
        sum = C3Vector(hypotf(sum.x, lamps.x), hypotf(sum.y, lamps.y), hypotf(sum.z, lamps.z));
    }

    return Saturate(sum + light.emissive);
}

Corner Place(const ReferenceVertex& vertex, const ReferenceLight& light, const C44Matrix& view, const C44Matrix& projection, uint32_t width, uint32_t height) {
    const C3Vector seen = vertex.position * view;
    const C3Vector normal = Turn(vertex.normal, view);
    Corner corner;
    const float x = seen.x * projection.a0 + seen.y * projection.b0 + seen.z * projection.c0 + projection.d0;
    const float y = seen.x * projection.a1 + seen.y * projection.b1 + seen.z * projection.c1 + projection.d1;
    corner.w = seen.x * projection.a3 + seen.y * projection.b3 + seen.z * projection.c3 + projection.d3;
    corner.x = (x / corner.w * 0.5f + 0.5f) * static_cast<float>(width);
    corner.y = (0.5f - y / corner.w * 0.5f) * static_cast<float>(height);

    const C3Vector received = ReceiveLight(light, vertex);
    const C3Vector way = seen * (1.0f / seen.Mag());
    const C3Vector reflected = way - normal * (2.0f * Dot(way, normal));
    // The same turned back to the eye, and half of it as in the map of a sphere.
    const C3Vector back = way * -1.0f;
    C3Vector sphere = back - normal * (2.0f * Dot(back, normal));
    sphere.z += 1.0f;
    sphere = sphere * (1.0f / sphere.Mag());
    const float fog = powf(std::max((light.fogEnd - seen.z) / (light.fogEnd - light.fogStart), 0.0f), light.fogDensity);
    corner.values = { received.x, received.y, received.z, vertex.layer, vertex.texcoords[0].x, vertex.texcoords[0].y, vertex.texcoords[1].x, vertex.texcoords[1].y, vertex.texcoords[2].x, vertex.texcoords[2].y,
        vertex.texcoords[3].x, vertex.texcoords[3].y, reflected.x, reflected.y, sphere.x * 0.5f + 0.5f, sphere.y * 0.5f + 0.5f, vertex.weights.x, vertex.weights.y, vertex.weights.z, vertex.weights.w, std::min(fog, 1.0f),
        Dot(light.shadowDirection, vertex.normal), light.between ? vertex.light.w : 1.0f,
        light.cutoff.x * vertex.position.x + light.cutoff.y * vertex.position.y + light.cutoff.z * vertex.position.z + light.cutoff.w };
    return corner;
}

struct Layers {
    C3Vector color;
    C3Vector added;
};

/** Number 23: a texture that is reflected, four layers, then the height of each in the alpha of another. */
Layers MixLayers(const ReferenceSurface& surface, const std::array<float, Corner::VALUES>& at) {
    constexpr size_t LAYERS = 4;
    constexpr size_t FIRST_LAYER = 1;
    constexpr size_t FIRST_HEIGHT = 5;
    constexpr Corner::VALUE SETS[LAYERS] = { Corner::U0, Corner::U1, Corner::U2, Corner::U3 };
    const float given = at[Corner::WEIGHT_R] + at[Corner::WEIGHT_G] + at[Corner::WEIGHT_B];
    std::array<float, LAYERS> shares = { at[Corner::WEIGHT_R], at[Corner::WEIGHT_G], at[Corner::WEIGHT_B], 1.0f - std::clamp(given, 0.0f, 1.0f) };

    for (size_t i = 0; i < LAYERS; i++) {
        const bool there = !surface.textures[FIRST_LAYER + i].texels.empty();
        const float height = Sample(surface.textures[FIRST_HEIGHT + i], at[SETS[i]], at[SETS[i] + 1]).alpha;
        shares[i] = there ? shares[i] * std::max(height, 0.004f) : 0.0f;
    }

    const float highest = *std::max_element(shares.begin(), shares.end());
    float sum = 0.0f;

    for (float& share : shares) {
        share *= 1.0f - std::clamp(highest - share, 0.0f, 1.0f);
        sum += share;
    }

    C3Vector color(0.0f, 0.0f, 0.0f);
    float alpha = 0.0f;

    for (size_t i = 0; i < LAYERS && sum > 0.0f; i++) {
        const Texel layer = Sample(surface.textures[FIRST_LAYER + i], at[SETS[i]], at[SETS[i] + 1]);
        color = color + layer.color * (shares[i] / sum);
        alpha += layer.alpha * (shares[i] / sum);
    }

    const C3Vector around = Sample(surface.textures[0], at[Corner::SPHERE_X], at[Corner::SPHERE_Y]).color;
    return { Mix(color, surface.tint, at[Corner::WEIGHT_A]), Times(color * alpha, around) };
}

/** The table of the numbers. */
C4Vector Shade(const ReferenceSurface& surface, const ReferenceLight& light, const std::array<float, Corner::VALUES>& at) {
    const auto read = [&](uint32_t texture, Corner::VALUE u) { return Sample(surface.textures[texture], at[u], at[u + 1]); };
    const Texel first = read(0, Corner::U0);
    Texel layer = first;
    C3Vector added(0.0f, 0.0f, 0.0f);
    C3Vector baked(0.0f, 0.0f, 0.0f);
    float alpha = first.alpha;

    switch (surface.shader) {
        case 13:
        case 6:
            layer = Mix(read(1, Corner::U1), first, at[Corner::LAYER]);
            alpha = surface.shader == 6 ? layer.alpha : 1.0f;
            break;

        case 4:
            alpha = 1.0f;
            break;

        case 3:
        case 5:
            added = read(1, Corner::REFLECTED_X).color * first.alpha;
            added = surface.shader == 5 ? Times(added, first.color) : added;
            alpha = 1.0f;
            break;

        case 7:
            layer = Mix(read(1, Corner::U1), first, at[Corner::LAYER]);
            added = Times(layer.color * layer.alpha, read(2, Corner::REFLECTED_X).color);
            break;

        case 9: {
            const Texel second = read(1, Corner::U1);
            added = second.color * (second.alpha * at[Corner::LAYER]);
            break;
        }

        case 11: {
            const Texel third = read(2, Corner::U1);
            const C3Vector shining = Times(first.color, read(1, Corner::SPHERE_X).color) * 2.0f;
            layer.color = Mix(Mix(shining, third.color, std::clamp(third.alpha * at[Corner::LAYER], 0.0f, 1.0f)), first.color, first.alpha);
            break;
        }

        case 12: {
            const Texel third = read(2, Corner::U1);
            added = Times(first.color * first.alpha, read(1, Corner::SPHERE_X).color) + third.color * (third.alpha * at[Corner::LAYER]);
            break;
        }

        case 15: {
            const Texel second = read(1, Corner::U1);
            layer.color = Mix(second.color * (1.0f - second.alpha), first.color, at[Corner::LAYER]);
            added = second.color * (second.alpha * (1.0f - at[Corner::LAYER]));
            break;
        }

        case 18:
        case 20: {
            const Texel second = read(1, Corner::U1);
            const Texel third = read(2, Corner::U2);
            const C3Vector covered = Mix(first.color, second.color, second.alpha);
            layer.color = Times(Mix(covered, first.color, surface.shader == 18 ? at[Corner::LAYER] : third.alpha), third.color) * 2.0f;
            break;
        }

        case 19:
            layer.color = Mix(first.color, Times(first.color, read(1, Corner::U1).color) * 2.0f, at[Corner::LAYER]);
            break;

        case 23: {
            const Layers layers = MixLayers(surface, at);
            layer.color = layers.color;
            added = layers.added;
            alpha = 1.0f;
            break;
        }

        case 21:
            layer.color = first.color * 0.875f;
            baked = read(1, Corner::U0).color * 1.38f;
            break;

        default:
            break;
    }

    // A surface along the light is not sure to be in the shadow.
    const float away = 1.2f - fabsf(at[Corner::FACING]);
    const float outside = at[Corner::OUTSIDE];
    const float shadowed = (light.shadowed ? outside : 0.0f) + (light.shadowedInside ? (1.0f - outside) * (1.0f - std::clamp(at[Corner::HEIGHT], 0.0f, 1.0f)) : 0.0f);
    const float dark = shadowed * (1.0f - std::clamp(away * away * away * away, 0.0f, 1.0f));
    const C3Vector received = C3Vector(at[Corner::LIGHT_R], at[Corner::LIGHT_G], at[Corner::LIGHT_B]) + baked;
    const C3Vector color = Times(layer.color, received) * (2.0f * (1.0f - SHADOW_STRENGTH * dark)) + added;
    const C3Vector shown = Mix(Mix(light.fogColorInside, light.fogColor, outside), color, at[Corner::FOG]);
    return Extend(shown, alpha * surface.opacity);
}

} // namespace

ReferencePicture DrawReference(const ReferenceSurface& surface, const ReferenceLight& light, std::span<const ReferenceVertex> vertices, std::span<const uint16_t> indices, const C44Matrix& view, const C44Matrix& projection,
    const CImVector& clear, uint32_t width, uint32_t height) {
    ReferencePicture picture;
    picture.image.width = width;
    picture.image.height = height;
    picture.known.resize(static_cast<size_t>(width) * height);

    for (size_t i = 0; i < picture.known.size(); i++) {
        picture.image.pixels.insert(picture.image.pixels.end(), { clear.b, clear.g, clear.r, clear.a });
    }

    const C3Vector behind = Color(C4Vector(clear));

    for (size_t first = 0; first + 3 <= indices.size(); first += 3) {
        std::array<Corner, 3> corners;

        for (size_t i = 0; i < 3; i++) {
            corners[i] = Place(vertices[indices[first + i]], light, view, projection, width, height);
        }

        const auto limits = std::minmax({ corners[0].x, corners[1].x, corners[2].x });
        const auto rows = std::minmax({ corners[0].y, corners[1].y, corners[2].y });
        const float area = (corners[1].x - corners[0].x) * (corners[2].y - corners[0].y) - (corners[2].x - corners[0].x) * (corners[1].y - corners[0].y);

        for (uint32_t y = static_cast<uint32_t>(std::max(rows.first, 0.0f)); y < height && static_cast<float>(y) <= rows.second; y++) {
            for (uint32_t x = static_cast<uint32_t>(std::max(limits.first, 0.0f)); x < width && static_cast<float>(x) <= limits.second; x++) {
                std::array<float, 3> shares;
                bool inside = true;
                float sum = 0.0f;

                // The share of a corner is the triangle of the pixel and the two others. Divided by the corner's distance it is
                // the one on the surface, not on the screen.
                // The middle of a pixel is at a whole number, as in Direct3D 9: the device moves all by half a pixel for it.
                for (size_t i = 0; i < 3; i++) {
                    const Corner& a = corners[(i + 1) % 3];
                    const Corner& b = corners[(i + 2) % 3];
                    const float twice = (b.x - a.x) * (static_cast<float>(y) - a.y) - (static_cast<float>(x) - a.x) * (b.y - a.y);
                    inside &= twice * (area > 0.0f ? 1.0f : -1.0f) > EDGE_PIXELS * hypotf(b.x - a.x, b.y - a.y);
                    shares[i] = twice / area / corners[i].w;
                    sum += shares[i];
                }

                if (!inside) {
                    continue;
                }

                std::array<float, Corner::VALUES> values = {};

                for (size_t value = 0; value < values.size(); value++) {
                    for (size_t i = 0; i < 3; i++) {
                        values[value] += corners[i].values[value] * shares[i] / sum;
                    }
                }

                const C4Vector shaded = Shade(surface, light, values);
                const C3Vector color = Mix(behind, Saturate(Color(shaded)), surface.blended ? std::clamp(shaded.w, 0.0f, 1.0f) : 1.0f);
                const size_t pixel = static_cast<size_t>(y) * width + x;
                const auto channel = [](float value) { return static_cast<uint8_t>(value * 255.0f + 0.5f); };
                picture.known[pixel] = true;
                picture.image.pixels[4 * pixel] = channel(color.z);
                picture.image.pixels[4 * pixel + 1] = channel(color.y);
                picture.image.pixels[4 * pixel + 2] = channel(color.x);
            }
        }
    }

    return picture;
}
