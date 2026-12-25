// The checks of the sky that need no graphics device: what is planned for a frame and in which order, the meshes, the
// places of what the blocks hold, written here a second time as rows, the records, what the models of the sky are given,
// and with a player's files what the programs read.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Sky.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: sky: %s\n", what);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t ZEROS = 0x1000;

/// Fills memory of the right size with a guard behind it, then memory one byte short, which must stay as it was.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    constexpr size_t GUARD = 32;
    Bytes bytes(size + GUARD, UNTOUCHED);
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);
    Expect(std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a fill wrote past its size");

    Bytes small(size, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(small.data(), size - 1)), "a fill refuses memory that is too small");
    Expect(std::all_of(small.begin(), small.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a refused fill writes nothing");

    bytes.resize(size);
    return bytes;
}

/// A light whose numbers all differ.
SkyLight SomeLight() {
    SkyLight light;
    light.colours = { { 0.01f, 0.02f, 0.03f }, { 0.11f, 0.12f, 0.13f }, { 0.21f, 0.22f, 0.23f }, { 0.31f, 0.32f, 0.33f }, { 0.41f, 0.42f, 0.43f }, { 0.51f, 0.52f, 0.53f } };
    light.bandColour = { 0.61f, 0.62f, 0.63f };
    light.towardSun = { 0.0f, 3.0f, 4.0f };
    light.glowStart = 0.75f;
    light.glowColour = { 0.71f, 0.72f, 0.73f };
    light.glowStrength = 0.8f;
    light.glowStrengthBelow = 0.4f;
    light.cloudColour = { 0.81f, 0.82f, 0.83f };
    light.cloudDensity = 0.5f;
    light.cloudSunColour = { 0.91f, 0.92f, 0.93f };
    light.cloudSunStrength = 0.6f;
    light.stars = 0.25f;
    light.dither = 0.004f;
    return light;
}

/// A view that looks along the world's x, as the frame of SomeFrame does.
SkyView SomeView() {
    const SceneFrame frame = SomeFrame();
    SkyView view;
    view.groundToView = frame.frame.groundToView;
    view.viewToClip = frame.frame.viewToClip;
    view.scale = 4.0f;
    return view;
}

std::vector<SkyPart> PartsOf(const SkyPlan& plan) {
    std::vector<SkyPart> parts;

    for (uint32_t i = 0; i < plan.stepCount; i++) {
        parts.push_back(plan.steps[i].part);
    }

    return parts;
}

const SkyStep* StepOf(const SkyPlan& plan, SkyPart part) {
    for (uint32_t i = 0; i < plan.stepCount; i++) {
        if (plan.steps[i].part == part) {
            return &plan.steps[i];
        }
    }

    return nullptr;
}

SkyPlan Planned(const SkySettings& settings, const SkyInputs& inputs) {
    SkyPlan plan;
    plan.stepCount = 99;
    PlanSky(settings, inputs, plan);
    return plan;
}

/// All a frame can have: stars, a sun and a moon, clouds, and no sky box.
SkyInputs FullInputs() {
    SkyInputs inputs;
    inputs.light = SomeLight();
    inputs.planetCount = 2;
    inputs.planets[1].layered = true;
    inputs.cloudPicture = true;
    inputs.starModel = true;
    return inputs;
}

// ---------------------------------------------------------------------------------------------------------------
// The plan
// ---------------------------------------------------------------------------------------------------------------

void CheckPlan() {
    using enum SkyPart;

    {
        SkySettings settings;
        settings.sky = false;
        const SkyPlan plan = Planned(settings, FullInputs());
        Expect(!plan.drawn && plan.stepCount == 0, "a sky that is off has no step");
        Expect(plan.plain.x == 0.51f && plan.plain.z == 0.53f, "a sky that is off is the colour of the horizon");
    }

    {
        const SkyPlan plan = Planned({}, FullInputs());
        Expect(plan.drawn && PartsOf(plan) == std::vector<SkyPart>{ Dome, Stars, Planet, Planet, Clouds }, "without a sky box: the dome, the stars, the sun and the moon, the clouds");
        Expect(plan.depth == SkyDepth::None, "a sky before the world has no depth test");
        Expect(plan.steps[0].blend == SkyBlend::None && plan.steps[0].programs == SkyPrograms(Dome, false), "the dome replaces what is there, by its own programs");
        Expect(plan.steps[1].blend == SkyBlend::OfBatches && plan.steps[1].alpha == 0.25f && plan.steps[1].programs.vertex.container.empty(), "the stars are a model, faded by the light");
        Expect(plan.steps[2].index == 0 && plan.steps[3].index == 1 && plan.steps[2].programs.pixel.entry == 0 && plan.steps[3].programs.pixel.entry == 1, "a planet in layers has the second programs");
        Expect(plan.steps[4].blend == SkyBlend::Alpha && plan.steps[4].alpha == 0.5f, "the clouds are blended, by their density");

        SkyPlan again;
        PlanSky({}, FullInputs(), again);
        Expect(again == plan, "the same input gives the same plan");
    }

    {
        SkyInputs inputs = FullInputs();
        inputs.order = SkyOrder::AfterWorld;
        Expect(Planned({}, inputs).depth == SkyDepth::WhereCleared, "a sky after the world is drawn where nothing was");
    }

    {
        SkySettings settings;
        settings.domeOnly = true;
        SkyInputs inputs = FullInputs();
        inputs.boxCount = 1;
        inputs.boxes[0] = { 0, 1.0f, true, false };
        Expect(PartsOf(Planned(settings, inputs)) == std::vector<SkyPart>{ Dome }, "the cheap sky is the dome alone, even under a sky box");
    }

    {
        // A row that has all three flags: a box that keeps the dome and asks for the band.
        SkyInputs inputs = FullInputs();
        inputs.cloudPicture = false;
        inputs.planetCount = 0;
        inputs.starModel = false;
        inputs.boxCount = 1;
        inputs.boxes[0] = { SKY_BOX_FULL_DAY | SKY_BOX_WITH_DOME | SKY_BOX_FOG_BAND, 1.0f, true, false };
        const SkyPlan plan = Planned({}, inputs);
        Expect(PartsOf(plan) == std::vector<SkyPart>{ Dome, Box, FogBand }, "a box that keeps the dome: dome, box, band");
        Expect(plan.steps[2].blend == SkyBlend::Alpha && plan.steps[2].alpha == 1.0f, "the band is blended");

        inputs.boxes[0].flags = SKY_BOX_FULL_DAY;
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Box }, "a whole box that does not keep the dome is alone");

        inputs.boxes[0].weight = 0.9f;
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Dome, Box }, "a box that is nearly whole keeps the dome");
        inputs.wholeBox = 0.8f;
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Box }, "the weight of a whole box is the caller's");

        inputs.boxes[0].weight = 0.6f;
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Dome, Box }, "a box that fades in shows the dome behind it");

        inputs.boxes[0].model = false;
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Dome }, "a box without a model is not drawn");
    }

    {
        // Between two lights: two boxes, one of which asks for the band.
        SkyInputs inputs = FullInputs();
        inputs.boxCount = 2;
        inputs.boxes[0] = { 0, 0.3f, true, false };
        inputs.boxes[1] = { SKY_BOX_FOG_BAND, 0.7f, true, false };
        const SkyPlan plan = Planned({}, inputs);
        Expect(PartsOf(plan) == std::vector<SkyPart>{ Dome, Stars, Planet, Planet, Clouds, Box, Box, FogBand }, "between two lights both boxes are drawn over the dome");
        Expect(plan.steps[5].index == 0 && plan.steps[5].alpha == 0.3f && plan.steps[6].index == 1 && plan.steps[6].alpha == 0.7f, "each box by its weight, in the order given");
        Expect(plan.steps[7].alpha == 0.7f, "the band by the weight of the boxes that ask for it");

        SkySettings settings;
        settings.skyBoxes = false;
        Expect(PartsOf(Planned(settings, inputs)) == std::vector<SkyPart>{ Dome, Stars, Planet, Planet, Clouds }, "without sky boxes: neither box nor band");

        inputs.boxes[0].weight = 0.0f;
        Expect(StepOf(Planned({}, inputs), Box)->index == 1, "a box that weighs nothing is left out");

        inputs.boxes[0] = { SKY_BOX_FOG_BAND, 0.25f, true, false };
        inputs.boxes[1].weight = 0.5f;
        Expect(StepOf(Planned({}, inputs), FogBand)->alpha == 0.75f, "two boxes that ask for the band: the sum of their weights");
    }

    {
        // The alpha of a planet goes once from the plan to its vertices.
        struct Vertex {
            Vector3 place;
            float red, green, blue, alpha;
            Vector2 coordinates;
        };

        SkyInputs inputs = FullInputs();
        inputs.planets[0].alpha = 0.5f;
        const SkyPlan plan = Planned({}, inputs);
        const SkyStep* step = StepOf(plan, Planet);
        Expect(step && step->alpha == 0.5f, "the step of a planet has its alpha");
        Bytes bytes(SKY_PLANET_VERTICES * SKY_PLANET_VERTEX_BYTES);
        Expect(step && FillSkyPlanetVertices(inputs.planets[0], step->alpha, false, bytes), "the vertices of a planet of the plan");
        Vertex first;
        std::memcpy(&first, bytes.data(), sizeof(first));
        Expect(first.alpha == 0.5f, "the alpha of a planet is in its vertices once");
    }

    {
        // A model of the sun and the moons, without a box model, at a small weight.
        SkyInputs inputs = FullInputs();
        inputs.boxCount = 1;
        inputs.boxes[0] = { 0, 0.25f, false, true };
        inputs.planets[0].alpha = 0.5f;
        SkyPlan plan = Planned({}, inputs);
        Expect(PartsOf(plan) == std::vector<SkyPart>{ Dome, Stars, CelestialBox, Planet, Planet, Clouds }, "a model of the sun and the moons is drawn without a box model");
        Expect(plan.steps[2].alpha == 0.25f && plan.steps[3].alpha == 0.375f && plan.steps[4].alpha == 0.75f, "the sun and the moons keep what their model does not weigh");

        SkySettings settings;
        settings.skyBoxes = false;
        Expect(PartsOf(Planned(settings, inputs)) == PartsOf(plan), "the model of the sun and the moons is not governed by the sky boxes");
        settings = {};
        settings.planets = false;
        Expect(PartsOf(Planned(settings, inputs)) == std::vector<SkyPart>{ Dome, Stars, Clouds }, "but by the planets");

        inputs.boxCount = 2;
        inputs.boxes[1] = { 0, 0.75f, false, true };
        plan = Planned({}, inputs);
        Expect(PartsOf(plan) == std::vector<SkyPart>{ Dome, Stars, CelestialBox, CelestialBox, Clouds } && plan.steps[3].index == 1 && plan.steps[3].alpha == 0.75f, "two such models that weigh everything leave no sun of ours");
    }

    {
        SkyInputs inputs = FullInputs();
        inputs.boxCount = 1;
        inputs.boxes[0] = { SKY_BOX_WITH_DOME, 1.0f, true, true };
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Dome, Stars, CelestialBox, Clouds, Box }, "a model of the sun and the moons takes their place");

        SkySettings settings;
        settings.planets = false;
        settings.stars = false;
        settings.skyCloudLOD = 0;
        Expect(PartsOf(Planned(settings, inputs)) == std::vector<SkyPart>{ Dome, Box }, "stars, planets and clouds can be switched off");
    }

    {
        SkyInputs inputs = FullInputs();
        inputs.light.stars = 0.0f;
        inputs.light.cloudDensity = 0.0f;
        inputs.planets[0].alpha = 0.0f;
        Expect(PartsOf(Planned({}, inputs)) == std::vector<SkyPart>{ Dome, Planet }, "what is not seen is not planned");
    }

    Expect(SkyPrograms(Dome, false).vertex == ProgramName{ "dnsky", 0, Stage::Vertex } && SkyPrograms(FogBand, false) == SkyPrograms(Dome, true), "the dome and the band share their programs");
    Expect(SkyPrograms(Clouds, false).pixel == ProgramName{ "dnclouds", 0, Stage::Pixel }, "the programs of the clouds");
    Expect(SkyPrograms(Planet, true).pixel == ProgramName{ "dnplanet", 1, Stage::Pixel } && SkyPrograms(Planet, false).vertex == ProgramName{ "dnplanet", 0, Stage::Vertex }, "the programs of the planets");
    Expect(SkyPrograms(Box, false) == ProgramPair{} && SkyPrograms(Stars, false) == ProgramPair{}, "a model has no programs of the sky");
}

// ---------------------------------------------------------------------------------------------------------------
// The meshes
// ---------------------------------------------------------------------------------------------------------------

struct Colour {
    float red, green, blue, alpha;
};

template <typename Value>
std::vector<Value> ValuesOf(const Bytes& bytes) {
    std::vector<Value> values(bytes.size() / sizeof(Value));
    std::memcpy(values.data(), bytes.data(), values.size() * sizeof(Value));
    return values;
}

/// Every index is of a vertex, and every vertex is in a triangle.
bool Whole(std::span<const uint16_t> indices, uint32_t vertices) {
    std::set<uint16_t> used(indices.begin(), indices.end());
    return used.size() == vertices && *used.rbegin() == vertices - 1;
}

/// No triangle is empty; every edge is between two triangles, but those of the open rim, from vertex @p rim on, which have
/// one and are as many as @p rimEdges.
bool Closed(std::span<const Vector3> places, std::span<const uint16_t> indices, uint32_t rim, uint32_t rimEdges) {
    std::map<std::pair<uint16_t, uint16_t>, uint32_t> edges;

    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const uint16_t corners[3] = { indices[i], indices[i + 1], indices[i + 2] };
        const Vector3& a = places[corners[0]];
        const Vector3& b = places[corners[1]];
        const Vector3& c = places[corners[2]];
        const Vector3 ab = { b.x - a.x, b.y - a.y, b.z - a.z };
        const Vector3 ac = { c.x - a.x, c.y - a.y, c.z - a.z };
        const Vector3 cross = { ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x };

        if (cross.x * cross.x + cross.y * cross.y + cross.z * cross.z < 1e-12f) {
            return false;
        }

        for (uint32_t side = 0; side < 3; side++) {
            const uint16_t from = corners[side];
            const uint16_t to = corners[(side + 1) % 3];
            edges[{ std::min(from, to), std::max(from, to) }]++;
        }
    }

    uint32_t open = 0;

    for (const auto& [edge, count] : edges) {
        if (count == 1 && edge.first >= rim) {
            open++;
        } else if (count != 2) {
            return false;
        }
    }

    return open == rimEdges;
}

/// Heights from 0 to 0.3, evenly.
std::vector<float> Rising(uint32_t count) {
    std::vector<float> heights(count);

    for (uint32_t i = 0; i < count; i++) {
        heights[i] = 0.3f * static_cast<float>(i) / static_cast<float>(count - 1);
    }

    return heights;
}

void CheckMeshes() {
    // An eye at 0.6 has its horizon at the arc cosine of that, in half turns, and as wide as 0.8.
    constexpr SkyShape SHAPE = { .domeSegments = 20, .cloudSegments = 12, .eye = 0.6f };
    constexpr float HORIZON = 0.29516724f;
    constexpr float WIDTH = 0.8f;
    constexpr std::array<float, SKY_DOME_HEIGHTS> DOME = { 0.0f, 0.06f, 0.12f, 0.18f, 0.24f, HORIZON, 1.0f };
    constexpr std::array<float, 5> CLOUDS = { 0.0f, 0.07f, 0.14f, 0.21f, HORIZON };
    constexpr std::array<SkyCloudRing, 5> RINGS = { { { 1.0f, 0.0f }, { 1.0f, 0.15f }, { 0.75f, 0.2f }, { 0.5f, 0.35f }, { 0.0f, 0.4f } } };
    constexpr uint32_t ROWS = CLOUDS.size();
    constexpr float NOT_A_NUMBER = std::numeric_limits<float>::quiet_NaN();

    {
        std::vector<Vector3> places(SkyDomeVertices(SHAPE));
        std::vector<uint16_t> indices(SkyDomeIndices(SHAPE));
        Expect(MakeSkyDome(SHAPE, DOME, places, indices) && Whole(indices, SkyDomeVertices(SHAPE)), "the dome is whole");
        Expect(Closed(places, indices, SkyDomeVertices(SHAPE), 0), "the dome is closed, without an empty triangle");
        Expect(!MakeSkyDome(SHAPE, DOME, std::span(places).first(SkyDomeVertices(SHAPE) - 1), indices) && !MakeSkyDome(SHAPE, DOME, places, std::span(indices).first(SkyDomeIndices(SHAPE) - 1)), "a dome is refused memory that is too small");
        Expect(Near(places[0].z, 1.0f - SHAPE.eye) && places[0].x == 0.0f, "the top of the dome is 0.4 over the eye");
        Expect(Near(places[SkyDomeVertices(SHAPE) - 1].z, -1.0f - SHAPE.eye), "its bottom is under the eye");

        const Vector3& first = places[1 + 4 * SHAPE.domeSegments];
        const Vector3& quarter = places[1 + 4 * SHAPE.domeSegments + SHAPE.domeSegments / 4];
        Expect(std::fabs(first.z) < 1e-6f && Near(first.y, WIDTH) && Near(quarter.x, WIDTH), "the last ring is the horizon, at the height of the eye");
        Expect(Near(places[1 + SHAPE.domeSegments].z, std::cos(0.12f * 3.14159265f) - SHAPE.eye), "a ring stands at the height it was given");
        Expect(places[1].z > places[1 + SHAPE.domeSegments].z && places[1 + SHAPE.domeSegments].z > places[1 + 2 * SHAPE.domeSegments].z, "the rings go down");

        const auto refused = [&](std::vector<float> heights) { return !MakeSkyDome(SHAPE, heights, places, indices); };
        Expect(refused({ 0.0f, 0.1f, 0.3f, 1.0f }) && refused({}) && refused({ 0.0f, 0.05f, 0.1f, 0.1f, 0.2f, 0.3f, 1.0f }) && refused({ 0.0f, 0.05f, NOT_A_NUMBER, 0.15f, 0.2f, 0.3f, 1.0f })
                && refused({ 0.01f, 0.05f, 0.1f, 0.15f, 0.2f, 0.3f, 1.0f }) && refused({ 0.0f, 0.05f, 0.1f, 0.15f, 0.2f, 0.3f, 0.9f }),
            "a dome is refused heights that are too few, out of order, no numbers or without its ends");

        const SkyLight light = SomeLight();
        const std::vector<Colour> colours = ValuesOf<Colour>(Filled(SkyDomeVertices(SHAPE) * SKY_COLOUR_BYTES, [&](std::span<std::byte> to) { return FillSkyDomeColours(SHAPE, light, to); }, "the colours of the dome"));
        Expect(colours[0].red == 0.01f && colours[0].alpha == 1.0f, "the top has the first colour");
        bool rings = true;

        for (uint32_t ring = 0; ring < SKY_DOME_RINGS; ring++) {
            for (uint32_t i = 0; i < SHAPE.domeSegments; i++) {
                const Colour& colour = colours[1 + ring * SHAPE.domeSegments + i];
                rings = rings && Near(colour.red, 0.11f + 0.1f * static_cast<float>(ring)) && Near(colour.blue, 0.13f + 0.1f * static_cast<float>(ring)) && colour.alpha == 1.0f;
            }
        }

        Expect(rings, "each ring has its colour, from the second down to the fog on the horizon");
        Expect(colours[SkyDomeVertices(SHAPE) - 1].green == 0.52f, "under the horizon the dome is the fog");
    }

    {
        std::vector<Vector3> places(SkyBandVertices(SHAPE));
        std::vector<uint16_t> indices(SkyBandIndices(SHAPE));
        Expect(MakeSkyBand(SHAPE, places, indices) && Whole(indices, SkyBandVertices(SHAPE)), "the band is whole");
        Expect(Closed(places, indices, 1 + SHAPE.domeSegments, SHAPE.domeSegments), "the band has no hole under its top");
        Expect(!MakeSkyBand(SHAPE, std::span(places).first(SkyBandVertices(SHAPE) - 1), indices), "a band is refused memory that is too small");
        Expect(std::fabs(places[1].z) < 1e-6f && Near(places[1 + SHAPE.domeSegments].z, SKY_BAND_TOP * WIDTH) && places[0].z < -1.0f, "the band goes from the bottom to its top over the horizon");

        const SkyLight light = SomeLight();
        const std::vector<Colour> colours = ValuesOf<Colour>(Filled(SkyBandVertices(SHAPE) * SKY_COLOUR_BYTES, [&](std::span<std::byte> to) { return FillSkyBandColours(SHAPE, light, 0.5f, to); }, "the colours of the band"));
        Expect(colours[0].alpha == 0.5f && colours[SHAPE.domeSegments].alpha == 0.5f && colours[1 + SHAPE.domeSegments].alpha == 0.0f && colours.back().alpha == 0.0f, "the band is whole up to the horizon and gone at its top");
        Expect(colours[3].red == 0.61f && colours.back().blue == 0.63f, "the band has its own colour");
    }

    {
        std::vector<Vector3> places(SkyCloudVertices(SHAPE, ROWS));
        std::vector<uint16_t> indices(SkyCloudIndices(SHAPE, ROWS));
        Expect(MakeSkyClouds(SHAPE, CLOUDS, places, indices) && Whole(indices, SkyCloudVertices(SHAPE, ROWS)), "the cap of the clouds is whole");
        Expect(Closed(places, indices, 1 + (ROWS - 2) * SHAPE.cloudSegments, SHAPE.cloudSegments), "the cap of the clouds has no hole over the horizon");
        Expect(!MakeSkyClouds(SHAPE, CLOUDS, places, std::span(indices).first(SkyCloudIndices(SHAPE, ROWS) - 1)), "clouds are refused memory that is too small");

        const auto refused = [&](std::vector<float> heights) { return !MakeSkyClouds(SHAPE, heights, places, indices); };
        Expect(refused({ 0.0f }) && refused(Rising(SKY_MOST_CLOUD_ROWS + 1)) && refused({ 0.0f, 0.2f, 0.1f }) && refused({ 0.0f, NOT_A_NUMBER }) && refused({ 0.0f, 0.2f, 1.0f }),
            "clouds are refused heights that are too few, too many, out of order, no numbers or at the bottom");

        std::vector<Vector3> manyPlaces(SkyCloudVertices(SHAPE, SKY_MOST_CLOUD_ROWS));
        std::vector<uint16_t> manyIndices(SkyCloudIndices(SHAPE, SKY_MOST_CLOUD_ROWS));
        Expect(MakeSkyClouds(SHAPE, Rising(SKY_MOST_CLOUD_ROWS), manyPlaces, manyIndices) && Whole(manyIndices, SkyCloudVertices(SHAPE, SKY_MOST_CLOUD_ROWS)), "clouds of the most heights are whole");
        Expect(std::fabs(places[SkyCloudVertices(SHAPE, ROWS) - 1].z) < 1e-6f && Near(places[0].z, 1.0f - SHAPE.eye), "the clouds go from the top to the horizon");

        struct Vertex {
            Colour colour;
            Vector2 coordinates;
        };

        const SkyLight light = SomeLight();
        const std::vector<Vertex> vertices = ValuesOf<Vertex>(Filled(SkyCloudVertices(SHAPE, ROWS) * SKY_CLOUD_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillSkyCloudVertices(SHAPE, light, RINGS, { 0.25f, 0.5f }, to); }, "the vertices of the clouds"));
        Expect(vertices[0].colour.red == 0.81f && vertices[0].colour.alpha == 0.5f, "the clouds have their colour and their density");

        SkyLight linear = light;
        linear.linear = true;
        const std::vector<Vertex> raised = ValuesOf<Vertex>(Filled(SkyCloudVertices(SHAPE, ROWS) * SKY_CLOUD_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillSkyCloudVertices(SHAPE, linear, RINGS, {}, to); }, "the vertices of the clouds"));
        Expect(Near(std::pow(raised[0].colour.red, 2.2f), 0.81f) && Near(std::pow(raised[5].colour.blue, 2.2f), 0.83f) && raised[0].colour.alpha == 0.5f, "in linear light the program of the clouds raises their colour back to what was given");
        Expect(vertices[0].coordinates.x == 0.75f && vertices[0].coordinates.y == 1.0f, "the middle of the picture is over the eye, moved by the drift");
        Expect(vertices.back().colour.alpha == 0.0f && Near(vertices[1 + 2 * SHAPE.cloudSegments].colour.alpha, 0.5f * 0.5f), "each height of the clouds has its alpha");

        Bytes memory(SkyCloudVertices(SHAPE, ROWS) * SKY_CLOUD_VERTEX_BYTES);
        const auto refusedRings = [&](const std::vector<SkyCloudRing>& rings) { return !FillSkyCloudVertices(SHAPE, light, rings, {}, memory); };
        const auto unseen = [&](const std::vector<float>& alphas) {
            std::vector<SkyCloudRing> rings;

            for (const float alpha : alphas) {
                rings.push_back({ alpha, 0.0f });
            }

            return refusedRings(rings);
        };
        Expect(unseen({ 1.0f }) && unseen(Rising(SKY_MOST_CLOUD_ROWS + 1)) && unseen({ 1.0f, 1.5f }) && unseen({ 1.0f, -0.5f }) && unseen({ 1.0f, NOT_A_NUMBER }), "clouds are refused alphas that are no shares");
        Expect(Near(vertices[1 + 3 * SHAPE.cloudSegments].coordinates.y, 1.4f) && Near(vertices[1 + 3 * SHAPE.cloudSegments + SHAPE.cloudSegments / 4].coordinates.x, 1.15f),
            "the picture reaches as far on the horizon as its ring says");
        Expect(Near(vertices[1].coordinates.y, 1.15f) && Near(vertices[1 + SHAPE.cloudSegments].coordinates.y, 1.2f) && Near(vertices[1 + 2 * SHAPE.cloudSegments].coordinates.y, 1.35f), "each height has the reach it was given");
        Expect(refusedRings({ { 1.0f, 0.0f }, { 1.0f, NOT_A_NUMBER } }) && refusedRings({ { 1.0f, 0.0f }, { 1.0f, std::numeric_limits<float>::infinity() } }), "clouds are refused a reach that is no number");
    }

    // Another shape: the defaults, whose horizon is at a third.
    {
        constexpr SkyShape PLAIN;
        constexpr std::array<float, SKY_DOME_HEIGHTS> LOWER = { 0.0f, 0.05f, 0.1f, 0.15f, 0.2f, 1.0f / 3.0f, 1.0f };
        const float around = std::sqrt(0.75f);
        std::vector<Vector3> places(SkyDomeVertices(PLAIN));
        std::vector<uint16_t> indices(SkyDomeIndices(PLAIN));
        Expect(Near(SkyHorizon(SHAPE), HORIZON) && Near(SkyHorizon(PLAIN), 1.0f / 3.0f), "the horizon is where the sphere is as high as the eye");
        Expect(MakeSkyDome(PLAIN, LOWER, places, indices) && Whole(indices, SkyDomeVertices(PLAIN)) && Closed(places, indices, SkyDomeVertices(PLAIN), 0), "a dome of another shape is whole and closed");
        Expect(std::fabs(places[1 + 4 * PLAIN.domeSegments].z) < 1e-6f && Near(places[1 + 4 * PLAIN.domeSegments].y, around), "its last ring is on its horizon");
        Expect(MakeSkyBand(PLAIN, places, indices) && std::fabs(places[1].z) < 1e-6f && Near(places[1 + PLAIN.domeSegments].z, SKY_BAND_TOP * around), "its band goes over its horizon");

        Bytes memory(SkyDomeVertices({ .domeSegments = SKY_MOST_SEGMENTS + 1 }) * SKY_COLOUR_BYTES);
        std::vector<Vector3> manyPlaces(SkyDomeVertices({ .domeSegments = SKY_MOST_SEGMENTS + 1 }));
        std::vector<uint16_t> manyIndices(SkyDomeIndices({ .domeSegments = SKY_MOST_SEGMENTS + 1 }));
        const auto takes = [&](const SkyShape& shape) {
            return std::array{ MakeSkyDome(shape, LOWER, manyPlaces, manyIndices), MakeSkyBand(shape, manyPlaces, manyIndices), MakeSkyClouds(shape, CLOUDS, manyPlaces, manyIndices),
                FillSkyDomeColours(shape, SomeLight(), memory), FillSkyBandColours(shape, SomeLight(), 1.0f, memory), FillSkyCloudVertices(shape, SomeLight(), RINGS, {}, memory) };
        };
        const auto refused = [&](const SkyShape& shape) { return takes(shape) == std::array{ false, false, false, false, false, false }; };
        Expect(takes({ .domeSegments = SKY_MOST_SEGMENTS, .cloudSegments = 3, .eye = 0.0f }) == std::array{ true, true, true, true, true, true }, "the bounds of a shape are taken");
        Expect(refused({ .domeSegments = 0 }) && refused({ .cloudSegments = 0 }) && refused({ .domeSegments = 2 }) && refused({ .cloudSegments = SKY_MOST_SEGMENTS + 1 }) && refused({ .domeSegments = SKY_MOST_SEGMENTS + 1 }) && refused({ .eye = 0.95f }) && refused({ .eye = -0.1f })
                && refused({ .eye = NOT_A_NUMBER }),
            "a shape out of its bounds is refused");
    }

    {
        struct Vertex {
            Vector3 place;
            Colour colour;
            Vector2 coordinates;
        };

        SkyPlanet planet;
        planet.toward = { 0.0f, 0.0f, 5.0f };
        planet.size = 0.2f;
        planet.colour = { 0.3f, 0.4f, 0.5f };
        planet.alpha = 0.5f;
        std::vector<Vertex> vertices = ValuesOf<Vertex>(Filled(SKY_PLANET_VERTICES * SKY_PLANET_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillSkyPlanetVertices(planet, 0.25f, false, to); }, "the vertices of a planet"));
        Expect(vertices[0].place.z == 1.0f && Near(vertices[0].place.x, -0.1f) && Near(vertices[3].place.x, 0.1f) && Near(std::fabs(vertices[0].place.y), 0.1f), "a planet is a square of its size at a distance of 1");
        Expect(vertices[0].colour.green == 0.4f && vertices[0].colour.alpha == 0.25f, "a planet has its colour, and the alpha of its step alone");
        Expect(vertices[0].coordinates.x == 0.0f && vertices[1].coordinates.x == 1.0f && vertices[1].coordinates.y == 0.0f && vertices[2].coordinates.y == 1.0f && vertices[3].coordinates.x == 1.0f, "the picture of a planet is laid once over it");

        // On the horizon: its lower half is gone, its top is whole.
        planet.toward = { 1.0f, 0.0f, 0.0f };
        vertices = ValuesOf<Vertex>(Filled(SKY_PLANET_VERTICES * SKY_PLANET_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillSkyPlanetVertices(planet, 0.5f, true, to); }, "the vertices of a planet"));
        Expect(vertices[0].place.z > 0.0f && vertices[0].colour.alpha == 0.5f && vertices[2].place.z < 0.0f && vertices[2].colour.alpha == 0.0f, "a planet fades out on the horizon");
        Expect(Near(std::pow(vertices[0].colour.red, 2.2f), 0.3f) && Near(std::pow(vertices[3].colour.blue, 2.2f), 0.5f), "in linear light the program of the planets raises their colour back to what was given");
        Expect(vertices[0].coordinates.y == 0.0f, "the top of the picture is up");

        // Its top is 0.1 over the horizon.
        planet.fadeHeight = 0.2f;
        vertices = ValuesOf<Vertex>(Filled(SKY_PLANET_VERTICES * SKY_PLANET_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillSkyPlanetVertices(planet, 0.5f, false, to); }, "the vertices of a planet"));
        Expect(Near(vertices[0].colour.alpha, 0.25f) && vertices[2].colour.alpha == 0.0f, "the height a planet fades from is a value");
        Bytes memory(SKY_PLANET_VERTICES * SKY_PLANET_VERTEX_BYTES);

        for (const float height : { 0.0f, -0.1f, 1.5f, NOT_A_NUMBER, std::numeric_limits<float>::infinity() }) {
            planet.fadeHeight = height;
            Expect(!FillSkyPlanetVertices(planet, 0.5f, false, memory), "a planet is refused a height to fade from that is out of its bounds");
        }

        planet.fadeHeight = 1.0f;
        Expect(FillSkyPlanetVertices(planet, 0.5f, false, memory), "the highest a planet fades from is taken");
        planet.fadeHeight = SkyPlanet().fadeHeight;

        planet.toward = {};
        vertices = ValuesOf<Vertex>(Filled(SKY_PLANET_VERTICES * SKY_PLANET_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillSkyPlanetVertices(planet, 1.0f, false, to); }, "the vertices of a planet"));
        Expect(std::isfinite(vertices[0].place.x) && vertices[0].place.z == 1.0f, "a planet without a direction is overhead");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks
// ---------------------------------------------------------------------------------------------------------------

void CheckBlocks() {
    {
        SkyView view = SomeView();
        Bytes block = Filled(SKY_VIEW_BYTES, [&](std::span<std::byte> to) { return FillSkyView(view, to); }, "the block of a view");
        // The world's x is forward, its y is to the left, its z is up; and the eye is not moved.
        Expect(FloatAt(block, 0, 0) == 0.0f && FloatAt(block, 0, 1) == 0.0f && FloatAt(block, 0, 3) == 4.0f && RowIs(block, 1, -6.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 2, 0.0f, 10.0f, 0.0f, 0.0f), "the view turns and scales the sky");
        Expect(RowIs(block, 3, 0.0f, 0.0f, 0.0f, 0.0f), "the view does not move the sky");
        Expect(FloatAt(block, 0, 2) < 4.0f && FloatAt(block, 0, 2) > 3.9999f, "a sky before the world is flat too, so that no end of the view cuts it");
        Expect(RowIs(block, 4, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 5, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(block, 6, 0.0f, 0.0f, 1.0f, 0.0f) && RowsAreZero(block, 7, 8), "the directions of the dome stay in the world's axes");

        view.linear = true;
        view.depth = SkyDepth::WhereCleared;
        block = Filled(SKY_VIEW_BYTES, [&](std::span<std::byte> to) { return FillSkyView(view, to); }, "the block of a view");
        Expect(FloatAt(block, 8, 1) == 1.0f, "linear light is told to the vertices");
        Expect(FloatAt(block, 0, 2) < 4.0f && FloatAt(block, 0, 2) > 3.9999f && FloatAt(block, 0, 3) == 4.0f && FloatAt(block, 3, 2) == 0.0f && FloatAt(block, 1, 2) == 0.0f, "a sky after the world lies just before a depth cleared to 1");

        view.clearedDepth = 0.0f;
        block = Filled(SKY_VIEW_BYTES, [&](std::span<std::byte> to) { return FillSkyView(view, to); }, "the block of a view");
        Expect(FloatAt(block, 0, 2) > 0.0f && FloatAt(block, 0, 2) < 1e-5f, "and just before one cleared to 0");
    }

    {
        SkyPlanet planet;
        planet.transforms[0] = { { 1.0f, 2.0f }, { 3.0f, 4.0f }, { 5.0f, 6.0f } };
        planet.transforms[2] = { { 7.0f, 8.0f }, { 9.0f, 10.0f }, { 11.0f, 12.0f } };
        const Bytes block = Filled(SKY_PLANET_VIEW_BYTES, [&](std::span<std::byte> to) { return FillSkyPlanetView(SomeView(), planet, to); }, "the block of a planet in layers");
        Expect(FloatAt(block, 0, 3) == 4.0f && FloatAt(block, 0, 2) < 4.0f && FloatAt(block, 0, 2) > 3.9999f && RowIs(block, 3, 0.0f, 0.0f, 0.0f, 0.0f), "a planet has the view of the dome");
        Expect(RowIs(block, 4, 1.0f, 3.0f, 0.0f, 0.0f) && RowIs(block, 5, 2.0f, 4.0f, 0.0f, 0.0f) && RowsAreZero(block, 6, 6) && RowIs(block, 7, 5.0f, 6.0f, 0.0f, 0.0f), "the first mask of a planet moves by its transform");
        Expect(RowIs(block, 8, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 9, 0.0f, 1.0f, 0.0f, 0.0f) && RowsAreZero(block, 10, 11), "a mask without a transform stays");
        Expect(RowIs(block, 12, 7.0f, 9.0f, 0.0f, 0.0f) && RowIs(block, 13, 8.0f, 10.0f, 0.0f, 0.0f) && RowIs(block, 15, 11.0f, 12.0f, 0.0f, 0.0f), "the third mask moves by the third");
    }

    {
        SkyLight light = SomeLight();
        Bytes block = Filled(SKY_DOME_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyDomePixel({}, light, to); }, "the pixel block of the dome");
        Expect(RowIs(block, 0, 0.75f, 0.8f, 0.0f, 0.0f) && RowIsNear(block, 1, 0.0f, 0.6f, 0.8f, 0.0f) && RowIs(block, 2, 0.71f, 0.72f, 0.73f, 0.4f), "the glow of the sun: where it starts, toward the sun, its colour and its two strengths");
        Expect(RowIs(block, 3, 0.004f, 0.0f, 0.0f, 0.0f) && RowIs(block, 4, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 5, 0.0f, 1.0f, 0.0f, 0.0f), "the dither reads its pattern texel by pixel");

        light.linear = true;
        light.glowStart = 0.99999f;
        block = Filled(SKY_DOME_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyDomePixel({}, light, to); }, "the pixel block of the dome");
        Expect(FloatAt(block, 1, 3) == 1.0f && FloatAt(block, 0, 0) < 0.99995f, "linear light is told, and the glow never starts at the sun itself");

        const auto off = [&](const SkySettings& settings, const char* what) {
            const Bytes none = Filled(SKY_DOME_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyDomePixel(settings, light, to); }, "the pixel block of the dome");
            Expect(FloatAt(none, 0, 0) > 1.0f && FloatAt(none, 0, 1) == 0.0f && RowIs(none, 2, 0.0f, 0.0f, 0.0f, 0.0f), what);
            return none;
        };

        SkySettings settings;
        settings.sunGlow = false;
        off(settings, "without the glow no cosine reaches its start");
        settings = {};
        settings.domeOnly = true;
        Expect(FloatAt(off(settings, "the cheap sky has no glow"), 3, 0) == 0.0f, "and no dither");
        settings = {};
        settings.dither = false;
        Expect(FloatAt(Filled(SKY_DOME_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyDomePixel(settings, light, to); }, "the pixel block of the dome"), 3, 0) == 0.0f, "the dither can be switched off");

        light.towardSun = {};
        const Bytes none = off({}, "without a sun there is no glow");
        Expect(RowIs(none, 1, 0.0f, 0.0f, 1.0f, 1.0f), "and the direction the program brings to length 1 is not zero");
    }

    {
        SkyLight light = SomeLight();
        light.linear = true;
        const Bytes block = Filled(SKY_CLOUD_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyCloudPixel({}, light, to); }, "the pixel block of the clouds");
        Expect(RowIsNear(block, 0, 0.0f, 0.6f, 0.8f, 0.6f) && FloatAt(block, 1, 3) == 1.0f, "the sun on the clouds: toward it, how much");
        Expect(Near(std::pow(FloatAt(block, 1, 0), 2.2f), 0.91f) && Near(std::pow(FloatAt(block, 1, 1), 2.2f), 0.92f) && Near(std::pow(FloatAt(block, 1, 2), 2.2f), 0.93f), "in linear light the program raises the colour of the sun on the clouds back to what was given");

        light.linear = false;
        const Bytes plain = Filled(SKY_CLOUD_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyCloudPixel({}, light, to); }, "the pixel block of the clouds");
        Expect(RowIs(plain, 1, 0.91f, 0.92f, 0.93f, 0.0f), "without linear light the colour of the sun on the clouds is given as it is");
        light.linear = true;

        SkySettings still;
        still.dither = false;
        const Bytes undithered = Filled(SKY_CLOUD_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyCloudPixel(still, light, to); }, "the pixel block of the clouds");
        Expect(FloatAt(undithered, 2, 0) == 0.0f && FloatAt(undithered, 0, 3) == FloatAt(block, 0, 3), "the dither of the clouds can be switched off");
        Expect(RowIs(block, 2, 0.004f, 0.0f, 0.0f, 0.0f) && RowIs(block, 3, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 4, 0.0f, 1.0f, 0.0f, 0.0f), "the dither of the clouds");

        const Bytes planet = Filled(SKY_PLANET_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillSkyPlanetPixel(light, to); }, "the pixel block of the planets");
        Expect(RowIs(planet, 0, 1.0f, 0.0f, 0.0f, 0.0f), "linear light is told to the planets");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The records
// ---------------------------------------------------------------------------------------------------------------

constexpr SkySlots SOME_SLOTS = { 40, 41, 42, 43, 44 };
constexpr SkyBlocks SOME_BLOCKS = { 0x2000, 0x3000, 0x4000, 0x5000, ZEROS };

/// What a record names that is not what stands for the unread: blocks from 0, pictures from 100, samplers from 200.
std::set<uint32_t> Named(const Bytes& record, uint32_t sampler) {
    std::set<uint32_t> named;

    for (uint32_t block = 0; block < RECORD_BLOCK_ADDRESSES; block++) {
        if (AddressAt(record, block * 8) != ZEROS) {
            named.insert(block);
        }
    }

    for (uint32_t image = 0; image < RECORD_IMAGES; image++) {
        if (ImageAt(record, image) != SOME_SLOTS.black) {
            named.insert(100 + image);
        }
    }

    for (uint32_t i = 0; i < RECORD_SAMPLERS; i++) {
        if (SamplerAt(record, i) != sampler) {
            named.insert(200 + i);
        }
    }

    return named;
}

Bytes PixelRecord(SkyPart part, const SkyPlanet* planet) {
    return Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillSkyPixelRecord(part, SOME_SLOTS, SOME_BLOCKS, planet, to); }, "a pixel record of the sky");
}

void CheckRecords() {
    using enum SkyPart;

    {
        const Bytes record = PixelRecord(Dome, nullptr);
        Expect(Named(record, SOME_SLOTS.clampSampler) == std::set<uint32_t>{ 1, 100 } && AddressAt(record, 8) == 0x3000 && ImageAt(record, 0) == 41, "the dome reads its block and the pattern of the dither");
        Expect(record == PixelRecord(FogBand, nullptr), "the band has the record of the dome");
    }

    {
        const Bytes record = PixelRecord(Clouds, nullptr);
        Expect(Named(record, SOME_SLOTS.clampSampler) == std::set<uint32_t>{ 1, 100, 102, 200 }, "the clouds read their block, their picture and the pattern");
        Expect(AddressAt(record, 8) == 0x4000 && AddressAt(record, 64) == ZEROS && ImageAt(record, 0) == 42 && ImageAt(record, 2) == 41 && SamplerAt(record, 0) == 43, "the picture of the clouds repeats");
    }

    {
        SkyPlanet planet;
        planet.pictures = { 50, 51, 52, 53, 54, 55, 56, 57 };
        Bytes record = PixelRecord(Planet, &planet);
        Expect(Named(record, SOME_SLOTS.clampSampler) == std::set<uint32_t>{ 0, 100 } && AddressAt(record, 0) == 0x5000 && ImageAt(record, 0) == 50 && AddressAt(record, 64) == ZEROS, "a planet reads its block and its picture, clamped");

        planet.layered = true;
        record = PixelRecord(Planet, &planet);
        Expect(Named(record, SOME_SLOTS.clampSampler) == std::set<uint32_t>{ 0, 100, 101, 102, 103, 104, 105, 106, 107 } && ImageAt(record, 7) == 57, "a planet in layers reads its eight pictures");

        bool inOrder = true;

        for (uint32_t i = 0; i < SKY_PLANET_PICTURES; i++) {
            inOrder = inOrder && ImageAt(record, i) == 50 + i;
        }

        Expect(inOrder, "each picture of a planet in layers is at its own place");

        Bytes none(RECORD_BYTES, UNTOUCHED);
        Expect(!FillSkyPixelRecord(Planet, SOME_SLOTS, SOME_BLOCKS, nullptr, none) && !FillSkyPixelRecord(Box, SOME_SLOTS, SOME_BLOCKS, nullptr, none) && !FillSkyPixelRecord(Stars, SOME_SLOTS, SOME_BLOCKS, nullptr, none)
            && std::ranges::all_of(none, [](std::byte byte) { return byte == UNTOUCHED; }), "a model, and a planet that is not given, have no record of the sky");
    }

    for (const SkyPart part : { Dome, FogBand, Clouds, Planet }) {
        const Bytes record = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillSkyVertexRecord(part, 0x2000, ZEROS, to); }, "a vertex record of the sky");
        Expect(AddressAt(record, 8) == 0x2000 && AddressAt(record, 0) == ZEROS && AddressAt(record, 16) == ZEROS, "the vertices read the view at the second block");
    }

    Bytes none(RECORD_BYTES, UNTOUCHED);
    Expect(!FillSkyVertexRecord(CelestialBox, 0x2000, ZEROS, none), "a model has no vertex record of the sky");
}

// ---------------------------------------------------------------------------------------------------------------
// The models of the sky
// ---------------------------------------------------------------------------------------------------------------

void CheckModels() {
    {
        SceneFrame frame = SomeFrame();
        const Fog fog;
        frame.frame.fogs = { &fog, 1 };
        frame.groupFogs = { &fog, 1 };
        SkyView view = SomeView();
        SceneFrame sky = MakeSkyBoxFrame(frame, view);
        Expect(sky.frame.groundToView.m[12] == 0.0f && sky.frame.groundToView.m[13] == 0.0f && sky.frame.groundToView.m[14] == 0.0f && sky.frame.previousGroundToView.m[14] == 0.0f, "a model of the sky is around the eye");
        Expect(sky.frame.groundToView.m[2] == 1.0f && sky.frame.groundToView.m[4] == -1.0f && sky.frame.groundToView.m[15] == 1.0f, "and turns with the view");
        Expect(sky.frame.fogs.empty() && sky.groupFogs.empty(), "it has no fog");
        Expect(sky.black == frame.black && sky.frame.layerSampler == frame.frame.layerSampler, "its slots are those of the frame");

        const auto flat = [&](const char* what) {
            const SceneFrame made = MakeSkyBoxFrame(frame, view);
            const auto& clip = made.frame.viewToClip.m;
            Expect(clip[10] < 1.0f && clip[10] > 0.9999f && clip[14] == 0.0f && clip[0] == 1.5f && clip[11] == 1.0f, what);
        };

        flat("before the world it lies just before the cleared depth, whatever its size");
        view.depth = SkyDepth::WhereCleared;
        flat("after the world it lies just before the cleared depth");

        view.clearedDepth = 0.0f;
        sky = MakeSkyBoxFrame(frame, view);
        Expect(sky.frame.viewToClip.m[10] > 0.0f && sky.frame.viewToClip.m[10] < 1e-5f, "and just before a depth cleared to 0");
    }

    {
        const ModelQuality quality = SkyBoxQuality({});
        Expect(!quality.shadows && !quality.occlusion && !quality.localLights && !quality.lightCells && !quality.fogs && !quality.fogGrid && !quality.softEdges && quality.layers && quality.reflections,
            "a model of the sky has no shadow, no local light and no fog, and all its layers");

        ModelQuality player;
        player.layers = false;
        player.fullLight = false;
        player.reflections = false;
        const ModelQuality lowered = SkyBoxQuality(player);
        Expect(!lowered.layers && !lowered.fullLight && !lowered.reflections && !lowered.shadows && !lowered.fogs, "what the player lowered for the models stays lowered for those of the sky");
    }

    {
        ModelMaterial material;
        material.softEdge = true;
        ModelMaterial sky = MakeSkyBoxMaterial(material, 1.0f);
        Expect(sky.unfogged && !sky.softEdge && sky.blend == ModelBlend::Opaque, "a whole box keeps its blends and is never fogged");
        Expect(MakeSkyBoxMaterial(material, 0.5f).blend == ModelBlend::Blended, "an opaque batch of a box that fades is blended");
        material.blend = ModelBlend::CutOut;
        Expect(MakeSkyBoxMaterial(material, 0.5f).blend == ModelBlend::Blended, "and so is a cut out one");
        material.blend = ModelBlend::Added;
        Expect(MakeSkyBoxMaterial(material, 0.5f).blend == ModelBlend::Added, "what is added stays added");

        ModelState state;
        state.alpha = 0.5f;
        state.fogCount = 2;
        state.inRoom = true;
        state.colour = { 0.8f, 0.6f, 0.4f };
        state.drawnShare = 0.5f;
        const ModelState faded = MakeSkyBoxState(state, ModelBlend::Blended, 0.5f);
        Expect(faded.alpha == 0.25f && faded.fogCount == 0 && faded.fogShare == 0.0f && !faded.inRoom, "the weight of a box multiplies the alpha of its batches, which take no fog");
        Expect(faded.colour.x == 0.8f && faded.drawnShare == 0.5f && MakeSkyBoxState(state, ModelBlend::Added, 0.5f).alpha == 0.25f && MakeSkyBoxState(state, ModelBlend::Added, 0.5f).colour.x == 0.8f,
            "what is blended or added by its alpha fades by it alone");

        const ModelState whole = MakeSkyBoxState(state, ModelBlend::AddedWhole, 0.5f);
        Expect(whole.alpha == 0.5f && whole.colour.x == 0.4f && whole.colour.y == 0.3f && whole.colour.z == 0.2f && whole.drawnShare == 0.5f, "what is added whatever its alpha fades by its colour");
        const ModelState over = MakeSkyBoxState(state, ModelBlend::AddedOver, 0.5f);
        Expect(over.alpha == 0.25f && over.colour.x == 0.4f && over.colour.z == 0.2f, "what holds its alpha in its colour fades by both");

        for (const ModelBlend blend : { ModelBlend::Multiplied, ModelBlend::MultipliedTwice }) {
            const ModelState shared = MakeSkyBoxState(state, blend, 0.5f);
            Expect(shared.alpha == 0.5f && shared.colour.x == 0.8f && shared.drawnShare == 0.25f && shared.fogCount == 0, "what multiplies fades by the share of its pixels");
        }

        const ModelState kept = MakeSkyBoxState(state, ModelBlend::AddedOver, 1.0f);
        Expect(kept.alpha == 0.5f && kept.colour.x == 0.8f && kept.drawnShare == 0.5f, "a whole box changes neither alpha, colour nor share");
    }

    Expect(SkyBoxTime(SKY_BOX_FULL_DAY, 0.25, 1000.0, 8000) == 2000.0, "a box of a full day is at the share of the day");
    Expect(SkyBoxTime(SKY_BOX_FULL_DAY, 1.5, 0.0, 8000) == 4000.0, "past midnight the day starts again");
    Expect(SkyBoxTime(SKY_BOX_FULL_DAY, -1e-18, 0.0, 8000) < 8000.0 && SkyBoxTime(SKY_BOX_FULL_DAY, -0.25, 0.0, 8000) == 6000.0, "a share just under 0 is never the full length");
    Expect(SkyBoxTime(0, 0.25, 10.5, 8000) == 2500.0, "any other box runs with the seconds, over and over");
    Expect(SkyBoxTime(0, 0.25, 10.5, 0) == 0.0 && SkyBoxTime(0, 0.0, -1.0, 8000) == 7000.0, "a box without an animation does not move, and no time is before its start");

    {
        const int8_t planes[] = { 2, 0, -1, 0, 2, 1 };
        std::array<uint32_t, 6> order = {};
        Expect(OrderSkyBoxBatches(planes, order) && order == std::array<uint32_t, 6>{ 2, 1, 3, 5, 0, 4 }, "the batches of a box by their plane, then as the file has them");
        Expect(!OrderSkyBoxBatches(planes, std::span(order).first(5)), "an order is refused memory that is too small");
    }

    {
        // A batch of a sky box is drawn by the programs without the list of fogs, whatever its file says.
        ModelMaterial material;
        material.shader = 0x4011;
        material.textureCount = 2;
        material.blend = ModelBlend::Blended;
        ProgramPair sky;
        ProgramPair fogged;
        const ModelChoice chosen = ChooseModelPrograms(MakeModelKind(MakeSkyBoxMaterial(material, 1.0f), ModelVertices::Still, SkyBoxQuality({}), {}), sky);
        ChooseModelPrograms(MakeModelKind(material, ModelVertices::Still, {}, {}), fogged);
        Expect(chosen == ModelChoice::Chosen && sky.pixel.container == fogged.pixel.container && sky.pixel.entry != fogged.pixel.entry, "a batch of a box has programs of its own, without fog");
    }
}

struct Wanted {
    ProgramName program;
    /// What it must read, as Reads::places has it, and what it may read besides.
    std::set<uint32_t> must;
    std::set<uint32_t> may;
};

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

uint32_t RunSkyChecks() {
    g_failures = 0;
    CheckPlan();
    CheckMeshes();
    CheckBlocks();
    CheckRecords();
    CheckModels();
    return g_failures;
}

uint32_t RunSkyFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;
    using enum SkyPart;

    g_failures = 0;

    SkyPlanet layered;
    layered.layered = true;
    layered.pictures = { 50, 51, 52, 53, 54, 55, 56, 57 };
    SkyPlanet plain = layered;
    plain.layered = false;

    // What a record names is what the program must read; the block of zeros and every sampler are always given.
    const auto pixel = [&](SkyPart part, const SkyPlanet* planet, std::set<uint32_t> more) {
        std::set<uint32_t> must = Named(PixelRecord(part, planet), UINT32_MAX);
        std::erase_if(must, [](uint32_t place) { return place >= 200; });
        must.insert(more.begin(), more.end());
        std::set<uint32_t> may = { 8 };

        for (uint32_t i = 0; i < RECORD_SAMPLERS; i++) {
            may.insert(200 + i);
        }

        return Wanted{ SkyPrograms(part, planet && planet->layered).pixel, must, may };
    };

    const std::vector<Wanted> wanted = {
        { SkyPrograms(Dome, false).vertex, { 1, 300, 301 }, {} },
        pixel(Dome, nullptr, {}),
        { SkyPrograms(Clouds, false).vertex, { 1, 300, 301, 302 }, {} },
        pixel(Clouds, nullptr, { 8, 200 }),
        { SkyPrograms(Planet, false).vertex, { 1, 300, 301, 302 }, {} },
        pixel(Planet, &plain, { 200 }),
        { SkyPrograms(Planet, true).vertex, { 1, 300, 301, 302 }, {} },
        pixel(Planet, &layered, { 200, 201, 202, 203, 204, 205, 206, 207 }),
    };

    std::set<size_t> found;
    std::set<uint32_t> capabilities;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || std::ranges::none_of(wanted, [&](const Wanted& one) { return SameName(one.program.container, name); })) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        for (size_t i = 0; i < wanted.size(); i++) {
            const Wanted& one = wanted[i];

            if (!SameName(one.program.container, name) || one.program.stage != container.ProgramStage() || found.count(i)) {
                continue;
            }

            found.insert(i);

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool read = container.Present(one.program.entry) && container.Program(one.program.entry, program, nullptr);
            const bool translated = read && Translate(program, {}, translation, &message) && translation.stage == one.program.stage && translation.readsRecords;
            Expect(translated, "a program of the sky is in the folder, translates for its stage and reads its record");

            if (!translated) {
                printf("       %s %u: %s\n", name.c_str(), one.program.entry, message.c_str());
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program of the sky is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            std::set<uint32_t> may = one.may;
            may.insert(one.must.begin(), one.must.end());
            const bool within = std::includes(may.begin(), may.end(), reads.places.begin(), reads.places.end()) && std::includes(reads.places.begin(), reads.places.end(), one.must.begin(), one.must.end());
            Expect(within, "a program of the sky reads what its record gives and nothing else");

            if (!within) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
        }
    }

    Expect(found.size() == wanted.size(), "every program of the sky is in the folder");
    printf("sky programs of the folder: %zu checked; capabilities:", found.size());

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
