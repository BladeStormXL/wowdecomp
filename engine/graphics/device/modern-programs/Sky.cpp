#include "engine/graphics/device/modern-programs/Sky.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include "engine/graphics/device/modern-programs/FrameBlocks.h"

namespace ModernPrograms {

namespace {

constexpr float HALF_TURN = 3.14159265358979f;

/// A planet is whole from this height on, at a distance of 1.
constexpr float PLANET_FADE_HEIGHT = 1.0f / 30.0f;

/// A glow that starts nearer to the sun than this would divide by nothing.
constexpr float GLOW_START_MAX = 0.9999f;
/// A start no cosine reaches.
constexpr float GLOW_NEVER = 2.0f;

/// How near the cleared depth the sky is put, as a share of the way to the middle of the depths.
constexpr float DEPTH_STEP = 4.8e-7f;

constexpr std::string_view DOME_CONTAINER = "dnsky";
constexpr std::string_view CLOUD_CONTAINER = "dnclouds";
constexpr std::string_view PLANET_CONTAINER = "dnplanet";

constexpr uint32_t SKY_BLOCK_REGISTER = 1;
constexpr uint32_t PLANET_PIXEL_REGISTER = 0;
constexpr uint32_t CLOUD_DITHER_IMAGE = 2;

/// Vertex stage, register 1, of the dome, the band and the clouds.
struct ViewBlock {
    /// A place is a row to the left of these four.
    Row toClip[4];
    /// The same for what the pixel program of the dome takes as the direction of a pixel.
    Row toDirection[4];
    /// y not 0: the colours of the vertices are brought out of linear light before they are mixed along a triangle.
    Row mode;
};

static_assert(sizeof(ViewBlock) == SKY_VIEW_BYTES);

/// Vertex stage, register 1, of a planet in layers.
struct PlanetViewBlock {
    Row toClip[4];
    /// For each of three masks: what its two coordinates take of the first of the square, of the second, a row that is
    /// not read, and what is added.
    Row masks[3][4];
};

static_assert(sizeof(PlanetViewBlock) == SKY_PLANET_VIEW_BYTES);

/// Pixel stage, register 1, of the dome and the band.
struct DomePixelBlock {
    /// x: the cosine at which the glow starts; y: its strength over the horizon.
    Row glow;
    /// Toward the sun, never zero; w not 0: linear light.
    Row sunAndMode;
    /// The colour of the glow; w: its strength under the horizon.
    Row glowColour;
    /// x: the strength of the dither; y, z: added to the place of the pixel.
    Row dither;
    /// From the place of a pixel in the pattern to the texel read.
    Row ditherAcross;
    Row ditherDown;
};

static_assert(sizeof(DomePixelBlock) == SKY_DOME_PIXEL_BYTES);

/// Pixel stage, register 1, of the clouds.
struct CloudPixelBlock {
    /// Toward the sun; w: how much it adds.
    Row sun;
    /// Its colour; w not 0: linear light.
    Row sunColourAndMode;
    Row dither;
    Row ditherAcross;
    Row ditherDown;
};

static_assert(sizeof(CloudPixelBlock) == SKY_CLOUD_PIXEL_BYTES);

struct Colour {
    float red = 0.0f;
    float green = 0.0f;
    float blue = 0.0f;
    float alpha = 1.0f;
};

static_assert(sizeof(Colour) == SKY_COLOUR_BYTES);

/// The pixel programs of the clouds and of the planets raise the colours they are given to this power in linear light.
constexpr float PROGRAM_POWER = 2.2f;

/// A colour for a program that raises it to PROGRAM_POWER itself: what gives the colour back once raised.
Vector3 BeforeRaised(const Vector3& colour, bool linear) {
    if (!linear) {
        return colour;
    }

    const auto root = [](float value) { return std::pow(std::max(value, 0.0f), 1.0f / PROGRAM_POWER); };
    return { root(colour.x), root(colour.y), root(colour.z) };
}

Colour ColourOf(const Vector3& colour, float alpha) {
    return { colour.x, colour.y, colour.z, alpha };
}

float Share(float value) {
    return value >= 0.0f ? std::min(value, 1.0f) : 0.0f;
}

Vector3 Cross(const Vector3& a, const Vector3& b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

/// Of length 1; @p otherwise for one that has no length.
Vector3 Unit(const Vector3& v, const Vector3& otherwise) {
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);

    if (!(length > 0.0f) || !std::isfinite(length)) {
        return otherwise;
    }

    return { v.x / length, v.y / length, v.z / length };
}

/// A point of the sphere, @p turn half turns from the top and @p around half turns around, from an eye that is @p eye over
/// the centre.
Vector3 OnSphere(float eye, float turn, float around) {
    const float theta = turn * HALF_TURN;
    const float phi = around * HALF_TURN;
    const float ring = std::sin(theta);
    return { std::sin(phi) * ring, std::cos(phi) * ring, std::cos(theta) - eye };
}

bool IsSound(const SkyShape& shape) {
    const auto segments = [](uint32_t count) { return count >= 3 && count <= SKY_MOST_SEGMENTS; };
    return segments(shape.domeSegments) && segments(shape.cloudSegments) && shape.eye >= 0.0f && shape.eye <= SKY_HIGHEST_EYE && std::isfinite(shape.cloudReach);
}

/// Whether heights go down the sphere: from its top on, each a number and greater than the one before, none past the bottom.
bool GoDown(std::span<const float> heights) {
    // What is no number is not greater than anything.
    return !heights.empty() && heights.front() == 0.0f && heights.back() <= 1.0f
        && std::adjacent_find(heights.begin(), heights.end(), [](float upper, float lower) { return !(lower > upper); }) == heights.end();
}

/// The triangles between a point and a ring of @p segments vertices.
uint16_t* Fan(uint16_t* indices, uint32_t point, uint32_t ring, uint32_t segments) {
    for (uint32_t i = 0; i < segments; i++) {
        *indices++ = static_cast<uint16_t>(point);
        *indices++ = static_cast<uint16_t>(ring + i);
        *indices++ = static_cast<uint16_t>(ring + (i + 1) % segments);
    }

    return indices;
}

/// The triangles between two rings.
uint16_t* Strip(uint16_t* indices, uint32_t upper, uint32_t lower, uint32_t segments) {
    for (uint32_t i = 0; i < segments; i++) {
        const uint32_t next = (i + 1) % segments;
        *indices++ = static_cast<uint16_t>(upper + i);
        *indices++ = static_cast<uint16_t>(lower + i);
        *indices++ = static_cast<uint16_t>(upper + next);
        *indices++ = static_cast<uint16_t>(upper + next);
        *indices++ = static_cast<uint16_t>(lower + i);
        *indices++ = static_cast<uint16_t>(lower + next);
    }

    return indices;
}

/// Copies vertices over the memory of the caller, once.
template <typename Vertex>
bool GiveAll(std::span<const Vertex> vertices, std::span<std::byte> to) {
    if (to.size() < vertices.size_bytes()) {
        return false;
    }

    std::memcpy(to.data(), vertices.data(), vertices.size_bytes());
    return true;
}

template <typename Vertex, size_t Count>
bool GiveAll(const std::array<Vertex, Count>& vertices, std::span<std::byte> to) {
    return GiveAll(std::span<const Vertex>(vertices), to);
}

float FlatDepth(const SkyView& view) {
    const float cleared = view.clearedDepth < 0.5f ? 0.0f : 1.0f;
    return cleared + (0.5f - cleared) * DEPTH_STEP;
}

/// From the meshes of the sky to the screen: the view without its move, scaled, then the projection.
void ToClip(const SkyView& view, Row rows[4]) {
    const Matrix& turn = view.groundToView;
    const Matrix& project = view.viewToClip;
    float numbers[MATRIX_SIDE][MATRIX_SIDE];

    for (uint32_t axis = 0; axis < 3; axis++) {
        for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
            const float sum = project.m[i] * turn.m[4 * axis] + project.m[4 + i] * turn.m[4 * axis + 1] + project.m[8 + i] * turn.m[4 * axis + 2];
            numbers[axis][i] = sum * view.scale;
        }
    }

    for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
        numbers[MATRIX_MOVE_ROW][i] = project.m[12 + i];
    }

    // Every vertex at one depth, just before the cleared one: nothing of the sky is cut by the two ends of the view.
    const float depth = FlatDepth(view);

    for (auto& row : numbers) {
        row[2] = depth * row[3];
    }

    for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
        rows[row] = { numbers[row][0], numbers[row][1], numbers[row][2], numbers[row][3] };
    }
}

bool BoxIsDrawn(const SkySettings& settings, const SkyBox& box) {
    return settings.skyBoxes && box.model && box.weight > 0.0f;
}

/// The model of the sun and the moons of a row is governed by the planets, whether the row has a box to draw or not.
bool CelestialIsDrawn(const SkySettings& settings, const SkyBox& box) {
    return settings.planets && box.celestialModel && box.weight > 0.0f;
}

void AddStep(SkyPlan& plan, const SkyStep& step) {
    if (plan.stepCount < MAX_SKY_STEPS) {
        plan.steps[plan.stepCount++] = step;
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The plan
// ---------------------------------------------------------------------------------------------------------------

ProgramPair SkyPrograms(SkyPart part, bool layered) {
    const auto pair = [](std::string_view container, uint32_t entry) {
        return ProgramPair{ { container, entry, Stage::Vertex }, { container, entry, Stage::Pixel } };
    };

    switch (part) {
        case SkyPart::Dome:
        case SkyPart::FogBand:
            return pair(DOME_CONTAINER, 0);

        case SkyPart::Clouds:
            return pair(CLOUD_CONTAINER, 0);

        case SkyPart::Planet:
            return pair(PLANET_CONTAINER, layered ? 1 : 0);

        case SkyPart::Stars:
        case SkyPart::Box:
        case SkyPart::CelestialBox:
            break;
    }

    return {};
}

void PlanSky(const SkySettings& settings, const SkyInputs& inputs, SkyPlan& plan) {
    plan = SkyPlan{};
    plan.plain = inputs.light.colours.fog;

    if (!settings.sky) {
        return;
    }

    plan.drawn = true;
    plan.depth = inputs.order == SkyOrder::AfterWorld ? SkyDepth::WhereCleared : SkyDepth::None;

    const SkyStep dome = { SkyPart::Dome, 0, SkyBlend::None, 1.0f, SkyPrograms(SkyPart::Dome, false) };

    if (settings.domeOnly) {
        AddStep(plan, dome);
        return;
    }

    const uint32_t boxCount = std::min(inputs.boxCount, MAX_SKY_BOXES);
    const uint32_t planetCount = std::min(inputs.planetCount, MAX_SKY_PLANETS);
    bool behind = true;
    float celestial = 0.0f;
    float band = 0.0f;

    for (uint32_t i = 0; i < boxCount; i++) {
        const SkyBox& box = inputs.boxes[i];

        if (CelestialIsDrawn(settings, box)) {
            celestial += box.weight;
        }

        if (!BoxIsDrawn(settings, box)) {
            continue;
        }

        // A whole box hides what is behind it, unless its row says to keep it.
        if (box.weight >= inputs.wholeBox && !(box.flags & SKY_BOX_WITH_DOME)) {
            behind = false;
        }

        if (box.flags & SKY_BOX_FOG_BAND) {
            band += box.weight;
        }
    }

    if (behind) {
        AddStep(plan, dome);

        if (settings.stars && inputs.starModel && inputs.light.stars > 0.0f) {
            AddStep(plan, { SkyPart::Stars, 0, SkyBlend::OfBatches, Share(inputs.light.stars), {} });
        }

        for (uint32_t i = 0; i < boxCount; i++) {
            if (CelestialIsDrawn(settings, inputs.boxes[i])) {
                AddStep(plan, { SkyPart::CelestialBox, static_cast<uint8_t>(i), SkyBlend::OfBatches, Share(inputs.boxes[i].weight), {} });
            }
        }

        // The sun and the moons made here keep what the models that replace them do not weigh.
        const float ordinary = 1.0f - Share(celestial);

        for (uint32_t i = 0; settings.planets && i < planetCount; i++) {
            const SkyPlanet& planet = inputs.planets[i];
            const float alpha = Share(planet.alpha) * ordinary;

            if (alpha > 0.0f && planet.size > 0.0f) {
                AddStep(plan, { SkyPart::Planet, static_cast<uint8_t>(i), SkyBlend::Alpha, alpha, SkyPrograms(SkyPart::Planet, planet.layered) });
            }
        }

        if (settings.skyCloudLOD > 0 && inputs.cloudPicture && inputs.light.cloudDensity > 0.0f) {
            AddStep(plan, { SkyPart::Clouds, 0, SkyBlend::Alpha, Share(inputs.light.cloudDensity), SkyPrograms(SkyPart::Clouds, false) });
        }
    }

    for (uint32_t i = 0; i < boxCount; i++) {
        if (BoxIsDrawn(settings, inputs.boxes[i])) {
            AddStep(plan, { SkyPart::Box, static_cast<uint8_t>(i), SkyBlend::OfBatches, Share(inputs.boxes[i].weight), {} });
        }
    }

    if (band > 0.0f) {
        AddStep(plan, { SkyPart::FogBand, 0, SkyBlend::Alpha, Share(band), SkyPrograms(SkyPart::FogBand, false) });
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The meshes
// ---------------------------------------------------------------------------------------------------------------

float SkyHorizon(const SkyShape& shape) {
    return std::acos(shape.eye) / HALF_TURN;
}

bool MakeSkyDome(const SkyShape& shape, std::span<const float> heights, std::span<Vector3> places, std::span<uint16_t> indices) {
    if (!IsSound(shape) || heights.size() != SKY_DOME_HEIGHTS || !GoDown(heights) || heights.back() != 1.0f || places.size() < SkyDomeVertices(shape) || indices.size() < SkyDomeIndices(shape)) {
        return false;
    }

    const uint32_t segments = shape.domeSegments;
    const uint32_t bottom = SkyDomeVertices(shape) - 1;
    places[0] = OnSphere(shape.eye, 0.0f, 0.0f);
    places[bottom] = OnSphere(shape.eye, 1.0f, 0.0f);

    for (uint32_t ring = 0; ring < SKY_DOME_RINGS; ring++) {
        for (uint32_t i = 0; i < segments; i++) {
            places[1 + ring * segments + i] = OnSphere(shape.eye, heights[1 + ring], 2.0f * static_cast<float>(i) / static_cast<float>(segments));
        }
    }

    uint16_t* next = Fan(indices.data(), 0, 1, segments);

    for (uint32_t ring = 0; ring + 1 < SKY_DOME_RINGS; ring++) {
        next = Strip(next, 1 + ring * segments, 1 + (ring + 1) * segments, segments);
    }

    Fan(next, bottom, 1 + (SKY_DOME_RINGS - 1) * segments, segments);
    return true;
}

bool FillSkyDomeColours(const SkyShape& shape, const SkyLight& light, std::span<std::byte> to) {
    if (!IsSound(shape)) {
        return false;
    }

    const SkyColours& colours = light.colours;
    const Vector3 rings[SKY_DOME_RINGS] = { colours.middle, colours.upperBand, colours.lowerBand, colours.smog, colours.fog };
    const uint32_t count = SkyDomeVertices(shape);
    std::array<Colour, SkyDomeVertices({ .domeSegments = SKY_MOST_SEGMENTS })> vertices;
    vertices[0] = ColourOf(colours.top, 1.0f);
    vertices[count - 1] = ColourOf(colours.fog, 1.0f);

    for (uint32_t ring = 0; ring < SKY_DOME_RINGS; ring++) {
        for (uint32_t i = 0; i < shape.domeSegments; i++) {
            vertices[1 + ring * shape.domeSegments + i] = ColourOf(rings[ring], 1.0f);
        }
    }

    return GiveAll(std::span<const Colour>(vertices).first(count), to);
}

bool MakeSkyBand(const SkyShape& shape, std::span<Vector3> places, std::span<uint16_t> indices) {
    if (!IsSound(shape) || places.size() < SkyBandVertices(shape) || indices.size() < SkyBandIndices(shape)) {
        return false;
    }

    // The top ring is on the sphere too, at the height the band ends.
    const uint32_t segments = shape.domeSegments;
    const float horizon = SkyHorizon(shape);
    const float top = std::acos(SKY_BAND_TOP * std::sin(horizon * HALF_TURN) + shape.eye) / HALF_TURN;
    places[0] = OnSphere(shape.eye, 1.0f, 0.0f);

    for (uint32_t i = 0; i < segments; i++) {
        const float around = 2.0f * static_cast<float>(i) / static_cast<float>(segments);
        places[1 + i] = OnSphere(shape.eye, horizon, around);
        places[1 + segments + i] = OnSphere(shape.eye, top, around);
    }

    uint16_t* next = Fan(indices.data(), 0, 1, segments);
    Strip(next, 1 + segments, 1, segments);
    return true;
}

bool FillSkyBandColours(const SkyShape& shape, const SkyLight& light, float alpha, std::span<std::byte> to) {
    if (!IsSound(shape)) {
        return false;
    }

    const uint32_t count = SkyBandVertices(shape);
    std::array<Colour, SkyBandVertices({ .domeSegments = SKY_MOST_SEGMENTS })> vertices;
    const float whole = Share(alpha);

    for (uint32_t i = 0; i < count; i++) {
        vertices[i] = ColourOf(light.bandColour, i <= shape.domeSegments ? whole : 0.0f);
    }

    return GiveAll(std::span<const Colour>(vertices).first(count), to);
}

bool MakeSkyClouds(const SkyShape& shape, std::span<const float> heights, std::span<Vector3> places, std::span<uint16_t> indices) {
    if (!IsSound(shape) || heights.size() < 2 || heights.size() > SKY_MOST_CLOUD_ROWS || !GoDown(heights) || heights.back() == 1.0f) {
        return false;
    }

    const uint32_t rows = static_cast<uint32_t>(heights.size());

    if (places.size() < SkyCloudVertices(shape, rows) || indices.size() < SkyCloudIndices(shape, rows)) {
        return false;
    }

    const uint32_t segments = shape.cloudSegments;
    places[0] = OnSphere(shape.eye, 0.0f, 0.0f);

    for (uint32_t row = 1; row < rows; row++) {
        for (uint32_t i = 0; i < segments; i++) {
            places[1 + (row - 1) * segments + i] = OnSphere(shape.eye, heights[row], 2.0f * static_cast<float>(i) / static_cast<float>(segments));
        }
    }

    uint16_t* next = Fan(indices.data(), 0, 1, segments);

    for (uint32_t row = 1; row + 1 < rows; row++) {
        next = Strip(next, 1 + (row - 1) * segments, 1 + row * segments, segments);
    }

    return true;
}

bool FillSkyCloudVertices(const SkyShape& shape, const SkyLight& light, std::span<const float> alphas, Vector2 drift, std::span<std::byte> to) {
    const bool shares = std::all_of(alphas.begin(), alphas.end(), [](float alpha) { return alpha >= 0.0f && alpha <= 1.0f; });

    if (!IsSound(shape) || alphas.size() < 2 || alphas.size() > SKY_MOST_CLOUD_ROWS || !shares) {
        return false;
    }

    struct Vertex {
        Colour colour;
        Vector2 coordinates;
    };

    static_assert(sizeof(Vertex) == SKY_CLOUD_VERTEX_BYTES);

    const uint32_t rows = static_cast<uint32_t>(alphas.size());
    std::array<Vertex, SkyCloudVertices({ .cloudSegments = SKY_MOST_SEGMENTS }, SKY_MOST_CLOUD_ROWS)> vertices;
    const float density = Share(light.cloudDensity);
    const Vector3 colour = BeforeRaised(light.cloudColour, light.linear);

    const auto vertex = [&](uint32_t row, float around) {
        const float reach = shape.cloudReach * static_cast<float>(row) / static_cast<float>(rows - 1);
        const float phi = around * HALF_TURN;
        return Vertex{ ColourOf(colour, alphas[row] * density), { std::sin(phi) * reach + 0.5f + drift.x, std::cos(phi) * reach + 0.5f + drift.y } };
    };

    vertices[0] = vertex(0, 0.0f);

    for (uint32_t row = 1; row < rows; row++) {
        for (uint32_t i = 0; i < shape.cloudSegments; i++) {
            vertices[1 + (row - 1) * shape.cloudSegments + i] = vertex(row, 2.0f * static_cast<float>(i) / static_cast<float>(shape.cloudSegments));
        }
    }

    return GiveAll(std::span<const Vertex>(vertices).first(SkyCloudVertices(shape, rows)), to);
}

bool FillSkyPlanetVertices(const SkyPlanet& planet, float alpha, bool linear, std::span<std::byte> to) {
    struct Vertex {
        Vector3 place;
        Colour colour;
        Vector2 coordinates;
    };

    static_assert(sizeof(Vertex) == SKY_PLANET_VERTEX_BYTES);

    const Vector3 toward = Unit(planet.toward, { 0.0f, 0.0f, 1.0f });
    const Vector3 right = Unit(Cross({ 0.0f, 0.0f, 1.0f }, toward), { 1.0f, 0.0f, 0.0f });
    const Vector3 up = Cross(toward, right);
    const float half = 0.5f * planet.size;
    const Vector3 colour = BeforeRaised(planet.colour, linear);
    std::array<Vertex, SKY_PLANET_VERTICES> vertices;

    for (uint32_t i = 0; i < SKY_PLANET_VERTICES; i++) {
        const float across = i & 1 ? half : -half;
        const float down = i & 2 ? -half : half;
        const Vector3 place = { toward.x + right.x * across + up.x * down, toward.y + right.y * across + up.y * down, toward.z + right.z * across + up.z * down };
        const float seen = Share(place.z / PLANET_FADE_HEIGHT);
        vertices[i] = { place, ColourOf(colour, Share(alpha) * seen), { i & 1 ? 1.0f : 0.0f, i & 2 ? 1.0f : 0.0f } };
    }

    return GiveAll(vertices, to);
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks and the records
// ---------------------------------------------------------------------------------------------------------------

bool FillSkyView(const SkyView& view, std::span<std::byte> to) {
    ViewBlock block;
    ToClip(view, block.toClip);
    // The places of the meshes are directions from the eye in the world's axes already.
    block.toDirection[0] = { 1.0f, 0.0f, 0.0f, 0.0f };
    block.toDirection[1] = { 0.0f, 1.0f, 0.0f, 0.0f };
    block.toDirection[2] = { 0.0f, 0.0f, 1.0f, 0.0f };
    block.mode.y = view.linear ? SWITCH_ON : 0.0f;
    return Give(block, to);
}

bool FillSkyPlanetView(const SkyView& view, const SkyPlanet& planet, std::span<std::byte> to) {
    PlanetViewBlock block;
    ToClip(view, block.toClip);

    for (uint32_t i = 0; i < planet.transforms.size(); i++) {
        const ModelTextureTransform& transform = planet.transforms[i];
        block.masks[i][0] = { transform.rowU.x, transform.rowV.x, 0.0f, 0.0f };
        block.masks[i][1] = { transform.rowU.y, transform.rowV.y, 0.0f, 0.0f };
        block.masks[i][3] = { transform.move.x, transform.move.y, 0.0f, 0.0f };
    }

    return Give(block, to);
}

bool FillSkyDomePixel(const SkySettings& settings, const SkyLight& light, std::span<std::byte> to) {
    DomePixelBlock block;
    const Vector3 sun = Unit(light.towardSun, {});
    const bool hasSun = sun.x != 0.0f || sun.y != 0.0f || sun.z != 0.0f;
    const bool glows = settings.sunGlow && !settings.domeOnly && hasSun && light.glowStart < 1.0f && (light.glowStrength > 0.0f || light.glowStrengthBelow > 0.0f);

    block.glow.x = glows ? std::min(light.glowStart, GLOW_START_MAX) : GLOW_NEVER;
    block.glow.y = glows ? light.glowStrength : 0.0f;
    block.sunAndMode = hasSun ? WithW(sun, 0.0f) : Row{ 0.0f, 0.0f, 1.0f, 0.0f };
    block.sunAndMode.w = light.linear ? SWITCH_ON : 0.0f;
    block.glowColour = WithW(glows ? light.glowColour : Vector3{}, glows ? light.glowStrengthBelow : 0.0f);
    block.dither.x = settings.dither && !settings.domeOnly ? std::max(light.dither, 0.0f) : 0.0f;
    block.ditherAcross.x = 1.0f;
    block.ditherDown.y = 1.0f;
    return Give(block, to);
}

bool FillSkyCloudPixel(const SkySettings& settings, const SkyLight& light, std::span<std::byte> to) {
    CloudPixelBlock block;
    const Vector3 sun = Unit(light.towardSun, {});
    block.sun = WithW(sun, std::max(light.cloudSunStrength, 0.0f));
    block.sunColourAndMode = WithW(BeforeRaised(light.cloudSunColour, light.linear), light.linear ? SWITCH_ON : 0.0f);
    block.dither.x = settings.dither ? std::max(light.dither, 0.0f) : 0.0f;
    block.ditherAcross.x = 1.0f;
    block.ditherDown.y = 1.0f;
    return Give(block, to);
}

bool FillSkyPlanetPixel(const SkyLight& light, std::span<std::byte> to) {
    return Give(Row{ light.linear ? SWITCH_ON : 0.0f, 0.0f, 0.0f, 0.0f }, to);
}

bool FillSkyPixelRecord(SkyPart part, const SkySlots& slots, const SkyBlocks& blocks, const SkyPlanet* planet, std::span<std::byte> to) {
    // That the pictures of a planet are read clamped, its moving masks too, is a guess.
    Record record = MakeUnreadRecord(blocks.zeros, slots.black, slots.clampSampler);

    switch (part) {
        case SkyPart::Dome:
        case SkyPart::FogBand:
            record.blocks[SKY_BLOCK_REGISTER] = blocks.domePixel;
            record.images[0] = slots.dither;
            break;

        case SkyPart::Clouds:
            record.blocks[SKY_BLOCK_REGISTER] = blocks.cloudPixel;
            record.images[0] = slots.clouds;
            record.images[CLOUD_DITHER_IMAGE] = slots.dither;
            record.samplers[0] = slots.repeatSampler;
            break;

        case SkyPart::Planet:
            if (!planet) {
                return false;
            }

            record.blocks[PLANET_PIXEL_REGISTER] = blocks.planetPixel;

            for (uint32_t i = 0; i < (planet->layered ? SKY_PLANET_PICTURES : 1); i++) {
                record.images[i] = planet->pictures[i];
            }

            break;

        case SkyPart::Stars:
        case SkyPart::Box:
        case SkyPart::CelestialBox:
            return false;
    }

    return Give(record, to);
}

bool FillSkyVertexRecord(SkyPart part, uint64_t view, uint64_t zeros, std::span<std::byte> to) {
    if (SkyPrograms(part, false).vertex.container.empty()) {
        return false;
    }

    Record record = MakeUnreadRecord(zeros, 0, 0);
    record.blocks[SKY_BLOCK_REGISTER] = view;
    return Give(record, to);
}

// ---------------------------------------------------------------------------------------------------------------
// The models of the sky
// ---------------------------------------------------------------------------------------------------------------

SceneFrame MakeSkyBoxFrame(const SceneFrame& frame, const SkyView& view) {
    SceneFrame sky = frame;
    sky.frame.groundToView = view.groundToView;
    sky.frame.viewToClip = view.viewToClip;

    for (Matrix* matrix : { &sky.frame.groundToView, &sky.frame.previousGroundToView }) {
        for (uint32_t i = 0; i < 3; i++) {
            matrix->m[4 * MATRIX_MOVE_ROW + i] = 0.0f;
        }
    }

    const float depth = FlatDepth(view);

    for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
        sky.frame.viewToClip.m[4 * row + 2] = depth * sky.frame.viewToClip.m[4 * row + 3];
    }

    sky.frame.origin = {};
    sky.frame.fogs = {};
    sky.groupFogs = {};
    return sky;
}

ModelQuality SkyBoxQuality(const ModelQuality& player) {
    ModelQuality quality = player;
    quality.shadows = false;
    quality.occlusion = false;
    quality.localLights = false;
    quality.lightCells = false;
    quality.fogs = false;
    quality.fogGrid = false;
    quality.softEdges = false;
    return quality;
}

ModelMaterial MakeSkyBoxMaterial(const ModelMaterial& material, float alpha) {
    ModelMaterial sky = material;
    sky.unfogged = true;
    sky.softEdge = false;

    if (alpha < 1.0f && (sky.blend == ModelBlend::Opaque || sky.blend == ModelBlend::CutOut)) {
        sky.blend = ModelBlend::Blended;
    }

    return sky;
}

ModelState MakeSkyBoxState(const ModelState& state, ModelBlend blend, float alpha) {
    ModelState sky = state;
    const float share = Share(alpha);

    switch (blend) {
        case ModelBlend::Opaque:
        case ModelBlend::CutOut:
        case ModelBlend::Blended:
        case ModelBlend::Added:
            sky.alpha = state.alpha * share;
            break;

        // What is added whatever the alpha fades by its colour alone.
        case ModelBlend::AddedWhole:
            sky.colour = { state.colour.x * share, state.colour.y * share, state.colour.z * share };
            break;

        case ModelBlend::AddedOver:
            sky.alpha = state.alpha * share;
            sky.colour = { state.colour.x * share, state.colour.y * share, state.colour.z * share };
            break;

        // Neither the alpha nor a darker colour brings a batch that multiplies nearer to changing nothing: it is drawn on
        // a share of its pixels. A guess.
        case ModelBlend::Multiplied:
        case ModelBlend::MultipliedTwice:
            sky.drawnShare = state.drawnShare * share;
            break;
    }

    sky.inRoom = false;
    sky.fogs = {};
    sky.fogCount = 0;
    sky.fogShare = 0.0f;
    return sky;
}

double SkyBoxTime(uint32_t flags, double dayShare, double seconds, uint32_t length) {
    if (length == 0) {
        return 0.0;
    }

    if (flags & SKY_BOX_FULL_DAY) {
        const double share = std::isfinite(dayShare) ? dayShare - std::floor(dayShare) : 0.0;
        // A share just under a whole one may round to it: the day then starts again.
        return share < 1.0 ? share * length : 0.0;
    }

    const double place = std::isfinite(seconds) ? std::fmod(seconds * 1000.0, static_cast<double>(length)) : 0.0;
    return place < 0.0 ? place + length : place;
}

bool OrderSkyBoxBatches(std::span<const int8_t> planes, std::span<uint32_t> order) {
    if (order.size() < planes.size()) {
        return false;
    }

    const std::span<uint32_t> used = order.first(planes.size());
    std::iota(used.begin(), used.end(), 0u);
    std::stable_sort(used.begin(), used.end(), [&](uint32_t a, uint32_t b) { return planes[a] < planes[b]; });
    return true;
}

} // namespace ModernPrograms
