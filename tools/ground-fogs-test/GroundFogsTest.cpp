// Checks MakeGroundFogs on states made here: which fogs a place has, their order and weights, the units and the
// neutral values of their numbers, the colours of the first one, that nothing jumps while the time goes from one row to
// the next, and that no number is ever not finite. And that the plants of a chunk stay where they are.
//
//   GroundFogsTest
//
// Returns 0 when every check holds, 1 when one fails.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <source_location>
#include <span>
#include <vector>
#include "engine/graphics/device/ScreenFogLevel.h"
#include "game/world/buildings/BuildingChunks.h"
#include "game/world/lighting/LightState.h"
#include "game/world/lighting/MapFogs.h"
#include "game/world/terrain/GrassRoom.h"
#include "game/world/terrain/GroundFogs.h"
#include "game/world/terrain/GroundPlants.h"
#include "game/world/terrain/SeenFogs.h"

// Macros of the headers of Windows.
#undef near
#undef far
#undef INFINITE

namespace {

using DayNight::LightCover;
using DayNight::LightState;
using ModernPrograms::GroundFog;
using ModernPrograms::GroundVector3;

constexpr float INFINITE = std::numeric_limits<float>::infinity();
constexpr float NOT_A_NUMBER = std::numeric_limits<float>::quiet_NaN();
constexpr float LARGEST = std::numeric_limits<float>::max();
constexpr float SMALLEST = std::numeric_limits<float>::denorm_min();

uint32_t s_checks = 0;
uint32_t s_failed = 0;

void Expect(bool right, const char* what, std::source_location where = std::source_location::current()) {
    s_checks++;

    if (!right) {
        s_failed++;
        printf("FAILED line %u: %s\n", static_cast<unsigned>(where.line()), what);
    }
}

/// From 0 to 1.
float Part(float value) {
    return std::min(std::max(value, 0.0f), 1.0f);
}

bool Near(float a, float b, float room = 1.0e-5f) {
    return std::fabs(a - b) <= room;
}

bool Near(const GroundVector3& a, const GroundVector3& b, float room = 1.0e-5f) {
    return Near(a.x, b.x, room) && Near(a.y, b.y, room) && Near(a.z, b.z, room);
}

bool Same(const GroundVector3& a, const GroundVector3& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

GroundVector3 Rgb(uint32_t r, uint32_t g, uint32_t b) {
    return { static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f };
}

/// a and b, by their parts.
GroundVector3 Mix(const GroundVector3& a, float partA, const GroundVector3& b, float partB) {
    return { a.x * partA + b.x * partB, a.y * partA + b.y * partB, a.z * partA + b.z * partB };
}

C3Vector Vector(const GroundVector3& colour) {
    return C3Vector(colour.x, colour.y, colour.z);
}

/// A state with the rows its covers point to. It is not copied once it has covers. The mixed columns of the covers stay
/// empty: they are not what the fogs are made from.
struct Place : LightState {
    std::array<LightDataRow, LightState::COVERS> before;
    std::array<LightDataRow, LightState::COVERS> after;
};

/// Far enough to leave the ends of the older fogs as they are.
constexpr float FAR_CLIP = 5000.0f;

GroundFogList FogsOf(const LightState& state, float farClip = FAR_CLIP) {
    return MakeGroundFogs(state, farClip);
}

/// A row with every column of an ordinary fog, a band of height and no colour for the sun.
LightDataRow FullRow() {
    LightDataRow row;
    row.skyFog = 0x5F4C5A;
    row.endFog = 0x765243;
    row.fogHeightColor = 0x835B3A;
    row.endFogHeightColor = 0x85685C;
    row.endFogDistance = 2000.0f;
    row.fogDensity = 3.0f;
    row.fogHeight = 50.0f;
    row.fogHeightScaler = 1.0f / 300.0f;
    row.fogHeightDensity = 1.5f;
    row.sunFogAngle = 1.0f;
    row.sunFogStrength = 1.0f;
    row.fogHeightCoefficients[0] = 0.00255f;
    row.fogHeightCoefficients[1] = 0.50607f;
    row.fogHeightCoefficients[2] = 0.36676f;
    row.fogHeightCoefficients[3] = 0.11429f;
    return row;
}

/// Another one, with a sun, and without the colours of the high places.
LightDataRow SunnyRow() {
    LightDataRow row;
    row.skyFog = 0x204060;
    row.endFog = 0x6080A0;
    row.endFogDistance = 500.0f;
    row.fogDensity = 6.0f;
    row.sunFog = 0xFFC080;
    row.sunFogAngle = 0.866f;
    row.sunFogStrength = 0.5f;
    return row;
}

/// A cover between two rows.
void AddCover(Place& state, const LightDataRow& before, const LightDataRow& after, float t, float share) {
    const uint32_t i = state.coverCount++;
    state.before[i] = before;
    state.after[i] = after;
    LightCover& cover = state.covers[i];
    cover.hasData = true;
    cover.share = share;
    cover.before = &state.before[i];
    cover.after = &state.after[i];
    cover.t = t;
}

/// A cover with one row, which is both.
void AddCover(Place& state, const LightDataRow& row, float share) {
    AddCover(state, row, row, 0.0f, share);
    LightCover& cover = state.covers[state.coverCount - 1];
    cover.after = cover.before;
}

/// A state of a newer map without covers. Its fog is a line from 200 to 1000 yards.
Place NewerMap() {
    Place state;
    state.newerMap = true;
    state.fog.color = Vector(Rgb(40, 80, 120));
    state.fog.end = 1000.0f;
    state.fog.startFraction = 0.2f;
    state.fog.rate = 2.5f;
    return state;
}

/// The fog of the state of NewerMap, alone.
bool IsOlderAlone(const GroundFogList& list) {
    const GroundFog& fog = list.fogs[0];
    const GroundVector3 colour = Rgb(40, 80, 120);
    return list.count == 1 && fog.older && fog.weight == 1.0f && Near(fog.start, 200.0f, 1.0e-3f) && fog.end == 1000.0f && fog.olderPower == 2.5f && Near(fog.nearColour, colour) && Near(fog.farColour, colour) &&
        fog.sunStrength == 0.0f;
}

bool ColoursAreIn(const GroundVector3& colour) {
    return colour.x >= 0.0f && colour.x <= 1.0f && colour.y >= 0.0f && colour.y <= 1.0f && colour.z >= 0.0f && colour.z <= 1.0f;
}

/// What holds for any state: the count, the order, and that every number is finite and in its range.
bool IsSound(const GroundFogList& list) {
    if (list.count == 0 || list.count > ModernPrograms::GROUND_MIXED_FOGS) {
        return false;
    }

    for (uint32_t i = 0; i < list.count; i++) {
        const GroundFog& fog = list.fogs[i];
        const float numbers[] = { fog.weight, fog.start, fog.end, fog.density, fog.offset, fog.height, fog.heightRange, fog.heightDensity, fog.heightSlack, fog.colourStart, fog.colourDistance, fog.sunCone,
            fog.sunStrength, fog.endFar, fog.endNear, fog.endShare, fog.olderPower, fog.heightCurve[0], fog.heightCurve[1], fog.heightCurve[2], fog.heightCurve[3], fog.endCurve[0], fog.endLowCurve[0] };

        for (const float number : numbers) {
            if (!std::isfinite(number)) {
                return false;
            }
        }

        if (!ColoursAreIn(fog.nearColour) || !ColoursAreIn(fog.farColour) || !ColoursAreIn(fog.lowNearColour) || !ColoursAreIn(fog.lowFarColour) || !ColoursAreIn(fog.sunColour)) {
            return false;
        }

        if (fog.weight <= 0.0f || fog.weight > 1.0f || fog.density < 0.0f || fog.heightDensity < 0.0f || fog.heightRange < 0.0f || fog.sunStrength < 0.0f || fog.sunCone >= 1.0f || fog.colourDistance <= 0.0f) {
            return false;
        }

        if (i > 0 && fog.weight > list.fogs[i - 1].weight) {
            return false;
        }
    }

    return true;
}

/// Whether the block the programs read has only finite numbers, for a view that looks along the world's x.
bool BlockIsFinite(const GroundFogList& list) {
    ModernPrograms::GroundFrame frame;
    frame.groundToView.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
    frame.width = 1920;
    frame.height = 1080;
    frame.light.sunDirection = { 0.0f, 0.6f, -0.8f };
    frame.fogs = list.View();
    std::array<std::byte, ModernPrograms::GROUND_SCENE_BYTES> block;

    if (!ModernPrograms::FillGroundScene(frame, block)) {
        return false;
    }

    for (size_t at = 0; at < block.size(); at += sizeof(float)) {
        float number;
        std::memcpy(&number, block.data() + at, sizeof(number));

        if (!std::isfinite(number)) {
            return false;
        }
    }

    return true;
}

void CheckOneCover() {
    Place state = NewerMap();
    AddCover(state, FullRow(), 1.0f);
    const GroundFogList list = FogsOf(state);
    const GroundFog& fog = list.fogs[0];
    const GroundFog neutral;

    Expect(list.count == 1 && list.View().size() == 1 && !fog.older && fog.weight == 1.0f, "one cover with the whole place is one fog");
    Expect(Same(fog.nearColour, Rgb(0x5F, 0x4C, 0x5A)) && Same(fog.farColour, Rgb(0x76, 0x52, 0x43)), "one cover: the near and the far colour of its row, not one bit away");
    Expect(Same(fog.lowNearColour, Rgb(0x83, 0x5B, 0x3A)) && Same(fog.lowFarColour, Rgb(0x85, 0x68, 0x5C)), "one cover: the two low colours of its row");
    Expect(Near(fog.density, 0.003f, 1.0e-9f) && Near(fog.heightDensity, 0.0015f, 1.0e-9f), "the densities are for a yard");
    Expect(fog.height == 50.0f && fog.heightRange == 1.0f / 300.0f, "the plane and the band");
    Expect(fog.colourDistance == 2000.0f && fog.colourStart == 0.0f, "the distance of the far colour");
    Expect(fog.heightCurve == std::array<float, 4>{ 0.11429f, 0.36676f, 0.50607f, 0.00255f }, "the curve of the height, the third power first");
    Expect(fog.sunStrength == 0.0f && fog.sunCone == 0.0f, "a sun without a colour is no sun, whatever its strength and its cone");
    Expect(fog.start == 0.0f && fog.end == neutral.end && fog.offset == 0.0f && fog.heightSlack == 0.0f && fog.endShare == 1.0f && fog.endFar == 1.0f && fog.endNear == 0.0f, "the rest is neutral");
    Expect(IsSound(list) && BlockIsFinite(list), "one cover: sound");

    // A share that lacks only the rounding, on either side of 1.
    state.covers[0].share = 0.99999f;
    Expect(FogsOf(state).count == 1 && Same(FogsOf(state).fogs[0].farColour, Rgb(0x76, 0x52, 0x43)), "rounding makes no fog and changes no colour");
    state.covers[0].share = 1.00001f;
    Expect(FogsOf(state).count == 1 && FogsOf(state).fogs[0].weight == 1.0f, "a share is never above 1");
}

void CheckColumnsNotGiven() {
    Place state = NewerMap();
    LightDataRow row;
    row.skyFog = 0x102030;
    row.fogDensity = 1000.0f;
    AddCover(state, row, 1.0f);
    const GroundFog neutral;
    GroundFog fog = FogsOf(state).fogs[0];
    Expect(fog.density == 1.0f, "a density of 1000 is 1 for a yard");
    Expect(fog.heightCurve == neutral.heightCurve && fog.heightRange == 0.0f && fog.height == 0.0f && fog.colourDistance == neutral.end && fog.end == neutral.end,
        "columns that are not given are neutral, and a far colour that is not given never comes");
    Expect(Same(fog.farColour, Rgb(0x10, 0x20, 0x30)) && Same(fog.lowNearColour, fog.nearColour) && Same(fog.lowFarColour, fog.nearColour), "the near colour stands for the others");

    // A band whose curve is left out: four zeros would give the high places their fog on the plane and under it too.
    state.before[0] = FullRow();
    std::fill(std::begin(state.before[0].fogHeightCoefficients), std::end(state.before[0].fogHeightCoefficients), 0.0f);
    fog = FogsOf(state).fogs[0];
    Expect(fog.heightCurve == neutral.heightCurve && fog.heightRange == 1.0f / 300.0f, "a curve of four zeros is the neutral one");

    // The colours that stand for one another.
    const auto colours = [&](uint32_t endFog, uint32_t low, uint32_t lowFar) {
        LightDataRow part;
        part.skyFog = 0x010101;
        part.endFog = endFog;
        part.fogHeightColor = low;
        part.endFogHeightColor = lowFar;
        part.fogHeightScaler = 0.01f;
        state.before[0] = part;
        return FogsOf(state).fogs[0];
    };
    fog = colours(0x020202, 0, 0);
    Expect(Same(fog.lowNearColour, Rgb(1, 1, 1)) && Same(fog.lowFarColour, Rgb(2, 2, 2)), "the ordinary colours stand for the low ones");
    fog = colours(0x020202, 0x030303, 0);
    Expect(Same(fog.lowNearColour, Rgb(3, 3, 3)) && Same(fog.lowFarColour, Rgb(2, 2, 2)), "the far colour stands for the low far one");
    fog = colours(0, 0x030303, 0);
    Expect(Same(fog.farColour, Rgb(1, 1, 1)) && Same(fog.lowFarColour, Rgb(3, 3, 3)), "without any far colour a low fog keeps its near one");
    fog = colours(0xFF020202, 0x030303, 0x040404);
    Expect(Same(fog.farColour, Rgb(2, 2, 2)) && Same(fog.lowFarColour, Rgb(4, 4, 4)), "the fourth byte of a colour is not read");

    // Numbers whose sign means nothing, and a plane under 0, which is a place like any other.
    row.fogHeightDensity = -5.0f;
    row.fogHeightScaler = -0.01f;
    row.fogHeight = -4000.0f;
    row.endFogDistance = -10.0f;
    state.before[0] = row;
    fog = FogsOf(state).fogs[0];
    Expect(fog.density == 1.0f && fog.heightDensity == 1.0f && fog.heightRange == 0.0f && fog.colourDistance == neutral.end, "signs: a band under 0 is none");
    row = FullRow();
    row.fogHeight = -4000.0f;
    row.fogDensity = -5.0f;
    state.before[0] = row;
    fog = FogsOf(state).fogs[0];
    Expect(!fog.older && fog.density == 0.0f && Near(fog.heightDensity, 0.0015f) && fog.height == -4000.0f, "a density under 0 is none, a plane under 0 is one like any other");

    // The columns whose use is not known change nothing.
    LightDataRow known = FullRow(), more = FullRow();
    more.fogEnd = 40.0f;
    more.fogScaler = -0.01f;
    more.fogStartOffset = 100.0f;
    more.fogZScalar = 2000.0f;
    more.mainFogStartDist = 2000.0f;
    more.mainFogEndDist = 10.0f;
    more.mainFogCoefficients[1] = 1.0f;
    state.before[0] = known;
    const GroundFog a = FogsOf(state).fogs[0];
    state.before[0] = more;
    const GroundFog b = FogsOf(state).fogs[0];
    Expect(a.start == b.start && a.end == b.end && a.offset == b.offset && a.colourStart == b.colourStart && a.heightSlack == b.heightSlack && a.endFar == b.endFar && a.endNear == b.endNear && a.endShare == b.endShare &&
            a.endCurve == b.endCurve && a.endLowCurve == b.endLowCurve,
        "a column whose use is not known leaves its value neutral");
}

void CheckSun() {
    Place state = NewerMap();
    AddCover(state, SunnyRow(), 1.0f);
    GroundFog fog = FogsOf(state).fogs[0];
    Expect(fog.sunCone == 0.866f && fog.sunStrength == 0.5f && Same(fog.sunColour, Rgb(0xFF, 0xC0, 0x80)), "the sun of a row");
    state.before[0].sunFogAngle = 1.0f;
    Expect(FogsOf(state).fogs[0].sunStrength == 0.0f && FogsOf(state).fogs[0].sunCone == 0.0f, "a cone that starts at 1 has no width");
    state.before[0].sunFogAngle = 0.0f;
    Expect(FogsOf(state).fogs[0].sunStrength == 0.5f && FogsOf(state).fogs[0].sunCone == 0.0f, "a cone of 0 is a value");

    // Beside a cover without a sun: the colour is not darkened, and each keeps its own strength.
    Place two = NewerMap();
    AddCover(two, FullRow(), 0.75f);
    AddCover(two, SunnyRow(), 0.25f);
    GroundFogList list = FogsOf(two);
    Expect(list.count == 2 && Near(list.fogs[0].sunColour, Rgb(0xFF, 0xC0, 0x80)) && list.fogs[0].sunStrength == 0.0f && list.fogs[1].sunStrength == 0.5f && list.fogs[1].sunCone == 0.866f, "the first fog has the colour of the sun of the second");

    // Two suns: by share and strength. 0.75 x 1 and 0.25 x 0.5 are 6 parts and 1.
    LightDataRow red = SunnyRow();
    red.sunFog = 0xFF0000;
    red.sunFogStrength = 1.0f;
    two.before[0] = red;
    list = FogsOf(two);
    Expect(Near(list.fogs[0].sunColour, Mix(Rgb(0xFF, 0, 0), 6.0f / 7.0f, Rgb(0xFF, 0xC0, 0x80), 1.0f / 7.0f)), "two suns are blended by how much they show");
}

void CheckTwoCovers() {
    const LightDataRow full = FullRow(), sunny = SunnyRow();
    Place state = NewerMap();
    // The covers come in any order: the larger share is the second here.
    AddCover(state, sunny, 0.25f);
    AddCover(state, full, 0.75f);
    const GroundFogList list = FogsOf(state);
    Expect(list.count == 2 && list.fogs[0].weight == 0.75f && list.fogs[1].weight == 0.25f && !list.fogs[0].older && !list.fogs[1].older, "two covers are two fogs, the larger share first");
    Expect(Near(list.fogs[0].density, 0.003f) && Near(list.fogs[1].density, 0.006f) && list.fogs[1].colourDistance == 500.0f, "each fog has its own numbers");
    Expect(Near(list.fogs[0].nearColour, Mix(Rgb(0x5F, 0x4C, 0x5A), 0.75f, Rgb(0x20, 0x40, 0x60), 0.25f)), "two covers: the near colour of the place");
    Expect(Near(list.fogs[0].farColour, Mix(Rgb(0x76, 0x52, 0x43), 0.75f, Rgb(0x60, 0x80, 0xA0), 0.25f)), "two covers: the far colour of the place");
    Expect(Near(list.fogs[0].lowNearColour, Mix(Rgb(0x83, 0x5B, 0x3A), 0.75f, Rgb(0x20, 0x40, 0x60), 0.25f)), "two covers: the near colour stands for the low one a cover leaves out");
    Expect(Near(list.fogs[0].lowFarColour, Mix(Rgb(0x85, 0x68, 0x5C), 0.75f, Rgb(0x60, 0x80, 0xA0), 0.25f)), "two covers: the far colour stands for the low far one a cover leaves out");
    Expect(Same(list.fogs[1].nearColour, Rgb(0x20, 0x40, 0x60)) && Same(list.fogs[1].farColour, Rgb(0x60, 0x80, 0xA0)), "the second fog keeps its own colours");

    // A cover that is hidden, or has no rows, is no fog.
    state.covers[0].share = 0.0f;
    state.covers[1].share = 1.0f;
    AddCover(state, sunny, 0.5f);
    state.covers[2].hasData = false;
    const GroundFogList one = FogsOf(state);
    Expect(one.count == 1 && Same(one.fogs[0].nearColour, Rgb(0x5F, 0x4C, 0x5A)) && one.fogs[0].weight == 1.0f, "a hidden cover and one without rows are left out");
}

void CheckOlderBesideCovers() {
    const GroundVector3 near = Rgb(0x5F, 0x4C, 0x5A), far = Rgb(0x76, 0x52, 0x43), other = Rgb(200, 30, 60);
    Place state = NewerMap();
    AddCover(state, FullRow(), 0.75f);
    state.fog.color = Vector(Mix(near, 0.75f, other, 0.25f));
    GroundFogList list = FogsOf(state);
    Expect(list.count == 2 && !list.fogs[0].older && list.fogs[1].older && Near(list.fogs[1].weight, 0.25f), "what the shares lack is an older fog");
    Expect(Near(list.fogs[1].start, 200.0f, 1.0e-3f) && list.fogs[1].end == 1000.0f && list.fogs[1].olderPower == 2.5f && list.fogs[1].sunStrength == 0.0f, "the line and the power of the older fog");
    Expect(Near(list.fogs[0].nearColour, Mix(near, 0.75f, other, 0.25f)), "with an older fog the near colour is the one of the state");
    Expect(Near(list.fogs[0].farColour, Mix(far, 0.75f, other, 0.25f)), "the far colour takes the part of the other lights in");
    Expect(Near(list.fogs[0].lowFarColour, Mix(Rgb(0x85, 0x68, 0x5C), 0.75f, other, 0.25f)), "so does the low far colour");

    // The older fog is the stronger one: it is first, and still holds the colours of the covers.
    state.covers[0].share = 0.25f;
    state.fog.color = Vector(Mix(near, 0.25f, other, 0.75f));
    list = FogsOf(state);
    Expect(list.count == 2 && list.fogs[0].older && Near(list.fogs[0].weight, 0.75f) && !list.fogs[1].older, "the older fog is first when its share is the larger one");
    Expect(Near(list.fogs[0].nearColour, Mix(near, 0.25f, other, 0.75f)) && Near(list.fogs[0].farColour, Mix(far, 0.25f, other, 0.75f)) && Near(list.fogs[0].lowNearColour, Mix(Rgb(0x83, 0x5B, 0x3A), 0.25f, other, 0.75f)),
        "an older fog that is first holds the far and the low colours of the others");
    Expect(list.fogs[0].colourStart >= 1.0e6f, "an older fog keeps to the near colour of the mix");

    // A blended colour the covers alone go past: the rest is at the end of its range, no further.
    state.covers[0].share = 0.9f;
    state.fog.color = C3Vector(0.0f, 0.0f, 1.0f);
    list = FogsOf(state);
    Expect(Near(list.fogs[0].nearColour, { near.x * 0.9f, near.y * 0.9f, near.z * 0.9f + 0.1f }) && IsSound(list), "a colour the shares cannot give stays in its range");

    // The part of the others goes to 0 without a step.
    state.covers[0].share = 0.997f;
    const GroundVector3 little = FogsOf(state).fogs[0].nearColour;
    state.covers[0].share = 0.9999f;
    const GroundFogList none = FogsOf(state);
    Expect(none.count == 1 && Near(little, none.fogs[0].nearColour, 1.0f / 255.0f), "no step in the colours where the older fog ends");
}

void CheckNoDensity() {
    LightDataRow thin = FullRow();
    thin.fogDensity = 0.0f;
    thin.fogHeightDensity = 0.0f;
    const GroundVector3 near = Rgb(0x5F, 0x4C, 0x5A), far = Rgb(0x76, 0x52, 0x43), other = Rgb(200, 30, 60);

    // Alone, with and without an end, and with a share the rounding took something from.
    for (const float end : { 0.0f, 3000.0f }) {
        for (const float share : { 1.0f, 0.9999f }) {
            Place state = NewerMap();
            thin.fogEnd = end;
            AddCover(state, thin, share);
            const GroundFogList list = FogsOf(state);
            const GroundFog& fog = list.fogs[0];
            Expect(list.count == 1 && fog.older && fog.weight == 1.0f && Near(fog.start, 200.0f, 1.0e-3f) && fog.end == 1000.0f && fog.olderPower == 2.5f, "a cover without a density: the older fog alone");
            Expect(Same(fog.nearColour, near) && Same(fog.farColour, far), "a cover without a density keeps its colours");
        }
    }

    // Beside a cover with a density: the colours are those of the same place when both have one.
    Place state = NewerMap();
    AddCover(state, SunnyRow(), 0.25f);
    AddCover(state, FullRow(), 0.75f);
    const GroundFogList both = FogsOf(state);
    state.before[1] = thin;
    GroundFogList list = FogsOf(state);
    Expect(list.count == 2 && list.fogs[0].older && list.fogs[0].weight == 0.75f && !list.fogs[1].older && list.fogs[1].weight == 0.25f && Near(list.fogs[1].density, 0.006f), "its share goes to the older fog, the other cover keeps its own");
    Expect(Same(list.fogs[0].nearColour, both.fogs[0].nearColour) && Same(list.fogs[0].farColour, both.fogs[0].farColour) && Same(list.fogs[0].lowNearColour, both.fogs[0].lowNearColour) &&
            Same(list.fogs[0].lowFarColour, both.fogs[0].lowFarColour) && Same(list.fogs[0].sunColour, both.fogs[0].sunColour),
        "the colours of the place do not jump when a density goes to 0");

    // Beside a lack: one older fog for both, and the colour of the other lights from the lack alone.
    state.covers[0].share = 0.3f;
    state.covers[1].share = 0.5f;
    const GroundVector3 sunnyNear = Rgb(0x20, 0x40, 0x60), sunnyFar = Rgb(0x60, 0x80, 0xA0);
    const GroundVector3 blended = Mix(Mix(sunnyNear, 0.3f, near, 0.5f), 1.0f, other, 0.2f);
    state.fog.color = Vector(blended);
    list = FogsOf(state);
    Expect(list.count == 2 && list.fogs[0].older && Near(list.fogs[0].weight, 0.7f) && Near(list.fogs[1].weight, 0.3f), "one older fog for the cover without a density and for the lack");
    Expect(Near(list.fogs[0].nearColour, blended) && Near(list.fogs[0].farColour, Mix(Mix(sunnyFar, 0.3f, far, 0.5f), 1.0f, other, 0.2f)), "the lack alone gives the colour of the other lights");

    // Alone beside a lack.
    state.covers[0].share = 0.0f;
    state.fog.color = Vector(Mix(near, 0.5f, other, 0.5f));
    list = FogsOf(state);
    Expect(list.count == 1 && list.fogs[0].older && list.fogs[0].weight == 1.0f && Near(list.fogs[0].nearColour, Mix(near, 0.5f, other, 0.5f)), "without any density the older fog is alone beside a lack too");

    // A density of the high places alone is a fog over a band, and none without one.
    state = NewerMap();
    LightDataRow high = FullRow();
    high.fogDensity = 0.0f;
    AddCover(state, high, 1.0f);
    list = FogsOf(state);
    Expect(list.count == 1 && !list.fogs[0].older && list.fogs[0].density == 0.0f && Near(list.fogs[0].heightDensity, 0.0015f), "a density of the high places alone is a fog of its own");
    state.before[0].fogHeightScaler = 0.0f;
    Expect(FogsOf(state).fogs[0].older, "a density of the high places without a band draws nothing");
}

void CheckMoreThanFour() {
    Place state = NewerMap();
    // Shares of 0.05 to 0.3, not in order; the row of each is told by its density.
    const float shares[6] = { 0.1f, 0.3f, 0.05f, 0.2f, 0.15f, 0.2f };
    GroundVector3 near;

    for (uint32_t i = 0; i < 6; i++) {
        LightDataRow row;
        row.skyFog = (20 + 30 * i) << 16;
        row.fogDensity = static_cast<float>(i + 1);
        AddCover(state, row, shares[i]);
        near.x += static_cast<float>(20 + 30 * i) / 255.0f * shares[i];
    }

    GroundFogList list = FogsOf(state);
    const auto is = [&](uint32_t fog, uint32_t cover) { return list.fogs[fog].weight == shares[cover] && Near(list.fogs[fog].density, static_cast<float>(cover + 1) / 1000.0f, 1.0e-7f); };
    Expect(list.count == 4 && is(0, 1) && is(1, 3) && is(2, 5) && is(3, 4), "six covers: the four with the largest shares, equal ones in the order they came");
    Expect(Near(list.fogs[0].nearColour, near), "the colours of the place count the covers that have no fog too");

    // Four covers and a small lack: the older fog is the one left out. A large lack takes the place of a cover.
    state.coverCount = 4;
    const float near1[4] = { 0.3f, 0.3f, 0.2f, 0.15f }, wide[4] = { 0.1f, 0.3f, 0.05f, 0.15f };

    for (uint32_t i = 0; i < 4; i++) {
        state.covers[i].share = near1[i];
    }

    list = FogsOf(state);
    Expect(list.count == 4 && !list.fogs[0].older && !list.fogs[1].older && !list.fogs[2].older && !list.fogs[3].older, "a small lack beside four covers is left out");

    for (uint32_t i = 0; i < 4; i++) {
        state.covers[i].share = wide[i];
    }

    list = FogsOf(state);
    Expect(list.count == 4 && list.fogs[0].older && Near(list.fogs[0].weight, 0.4f) && list.fogs[3].weight == 0.1f, "a large lack takes the place of the least cover");

    // More covers than the state has room for: the count is not trusted.
    state.coverCount = 1000;
    Expect(IsSound(FogsOf(state)), "a count past the covers");
}

void CheckOlderAlone() {
    Place state = NewerMap();
    Expect(IsOlderAlone(FogsOf(state)), "no cover: the older fog alone");
    AddCover(state, FullRow(), 1.0f);
    Expect(!IsOlderAlone(FogsOf(state)), "a cover is used");
    state.newerMap = false;
    Expect(IsOlderAlone(FogsOf(state)), "a map of the 3.3.5 tables: the older fog alone");
    state.newerMap = true;
    state.liquidLight = true;
    Expect(IsOlderAlone(FogsOf(state)), "the light of a liquid: the older fog alone");
    state.liquidLight = false;
    state.overrideLight = true;
    Expect(IsOlderAlone(FogsOf(state)), "a set that takes the place of the light: the older fog alone");
    state.overrideLight = false;
    state.covers[0].share = 0.0f;
    Expect(IsOlderAlone(FogsOf(state)), "shares of 0: the older fog alone");
    state.covers[0].share = NOT_A_NUMBER;
    Expect(IsOlderAlone(FogsOf(state)), "a share that is no number is 0");
    state.covers[0].share = 1.0f;
    state.covers[0].hasData = false;
    Expect(IsOlderAlone(FogsOf(state)), "a cover without rows: the older fog alone");

    // A fog that starts behind the eye, then ends that are none. Without an end above 0 the older fog draws nothing.
    state = NewerMap();
    state.fog.startFraction = -0.5f;
    Expect(FogsOf(state).fogs[0].start == -500.0f, "a start behind the eye");

    for (const float end : { 0.0f, -INFINITE, NOT_A_NUMBER }) {
        state.fog.end = end;
        const GroundFogList list = FogsOf(state);
        Expect(list.count == 1 && list.fogs[0].older && list.fogs[0].end == 0.0f && IsSound(list) && BlockIsFinite(list), "an end of 0 or without a number draws nothing");
    }

    // The state before the first frame.
    const GroundFogList first = FogsOf(LightState());
    Expect(first.count == 1 && first.fogs[0].older && first.fogs[0].end == 0.0f && IsSound(first) && BlockIsFinite(first), "the state before the first frame");
}

void CheckTimes() {
    // At the row before and at the row after the fog is that row, whatever the other one leaves out.
    const LightDataRow full = FullRow(), sunny = SunnyRow();
    Place state = NewerMap();
    AddCover(state, full, sunny, 0.0f, 1.0f);
    GroundFog fog = FogsOf(state).fogs[0];
    Expect(fog.weight == 1.0f && fog.density == 3.0f / 1000.0f && fog.heightDensity == 1.5f / 1000.0f && fog.height == 50.0f && fog.heightRange == 1.0f / 300.0f && fog.colourDistance == 2000.0f && fog.sunStrength == 0.0f &&
            fog.heightCurve == std::array<float, 4>{ 0.11429f, 0.36676f, 0.50607f, 0.00255f } && Same(fog.nearColour, Rgb(0x5F, 0x4C, 0x5A)) && Same(fog.lowFarColour, Rgb(0x85, 0x68, 0x5C)),
        "at the row before the fog is that row");
    state.covers[0].t = 1.0f;
    fog = FogsOf(state).fogs[0];
    Expect(Near(fog.density, 0.006f, 1.0e-8f) && fog.heightDensity == fog.density && fog.heightRange == 0.0f && fog.colourDistance == 500.0f && fog.sunStrength == 0.5f && fog.sunCone == 0.866f && Near(fog.farColour, Rgb(0x60, 0x80, 0xA0)) &&
            Near(fog.lowFarColour, Rgb(0x60, 0x80, 0xA0)),
        "at the row after the fog is that row: without a band it is the same at all heights");

    // Halfway: what a row leaves out does not pull the value of the other one.
    state.covers[0].t = 0.5f;
    fog = FogsOf(state).fogs[0];
    Expect(Near(fog.density, 0.0045f) && Near(fog.heightDensity, 0.00375f) && fog.height == 50.0f && fog.colourDistance == 1250.0f && fog.sunStrength == 0.25f && fog.sunCone == 0.866f && Near(fog.sunColour, Rgb(0xFF, 0xC0, 0x80)),
        "halfway between two rows");

    // A time that is none, and rows that are missing.
    state.covers[0].t = NOT_A_NUMBER;
    Expect(FogsOf(state).fogs[0].density == 3.0f / 1000.0f, "a time that is no number is that of the row before");
    state.covers[0].t = 7.0f;
    Expect(Near(FogsOf(state).fogs[0].density, 0.006f), "a time past the row after is that row");
    state.covers[0].before = nullptr;
    state.covers[0].t = 0.0f;
    Expect(Near(FogsOf(state).fogs[0].density, 0.006f), "a row alone stands for both");
    state.covers[0].after = nullptr;
    Expect(IsOlderAlone(FogsOf(state)), "a cover without its rows is left out");

    // The mixed columns are not read.
    state = NewerMap();
    AddCover(state, full, 1.0f);
    state.covers[0].data.fogDensity = 50.0f;
    state.covers[0].given = ~0ull;
    Expect(FogsOf(state).fogs[0].density == 3.0f / 1000.0f, "the fog is made from the two rows");

    // One of the rows has no density: its part of the time goes to the older fog.
    LightDataRow thin = full;
    thin.fogDensity = 0.0f;
    thin.fogHeightDensity = 0.0f;
    state = NewerMap();
    AddCover(state, sunny, thin, 0.25f, 1.0f);
    GroundFogList list = FogsOf(state);
    Expect(list.count == 2 && !list.fogs[0].older && list.fogs[0].weight == 0.75f && Near(list.fogs[0].density, 0.006f) && list.fogs[1].older && list.fogs[1].weight == 0.25f, "the fog of a row fades to the older one");
    Expect(Near(list.fogs[0].nearColour, Mix(Rgb(0x20, 0x40, 0x60), 0.75f, Rgb(0x5F, 0x4C, 0x5A), 0.25f)), "the colours are those of both rows");
    state.covers[0].t = 0.75f;
    list = FogsOf(state);
    Expect(list.count == 2 && list.fogs[0].older && list.fogs[0].weight == 0.75f && Near(list.fogs[1].density, 0.006f), "the older fog comes first when it has most of the time");

    // A sun whose cover has no fog of its own is not in the colour of the others.
    LightDataRow thinSun = SunnyRow();
    thinSun.fogDensity = 0.0f;
    thinSun.sunFog = 0x0000FF;
    state = NewerMap();
    AddCover(state, sunny, 0.5f);
    AddCover(state, thinSun, 0.5f);
    Expect(Near(FogsOf(state).fogs[0].sunColour, Rgb(0xFF, 0xC0, 0x80)), "a sun that never shows does not colour the others");
}

void CheckFarClip() {
    const auto older = [](float end, float farClip) {
        Place state = NewerMap();
        state.fog.end = end;
        return FogsOf(state, farClip).fogs[0];
    };
    GroundFog fog = older(1000.0f, 500.0f);
    Expect(fog.end == 500.0f && Near(fog.start, 100.0f, 1.0e-3f), "a far clip nearer than the end: the fog ends there, and starts at its part of it");
    fog = older(1000.0f, 1500.0f);
    Expect(fog.end == 1000.0f && Near(fog.start, 200.0f, 1.0e-3f), "a far clip past the end changes nothing");

    for (const float none : { 0.0f, -100.0f, INFINITE, NOT_A_NUMBER }) {
        Expect(older(1000.0f, none).end == 1000.0f, "a far clip that is none changes nothing");
    }

    Expect(older(INFINITE, 500.0f).end == 500.0f && older(INFINITE, INFINITE).end == 0.0f, "an end without a limit is at the far clip; without a far clip it draws nothing");

    // A map without a light: an end past any far clip, a start halfway, a power of 4.
    LightState state;
    state.fog.end = 1.0e10f;
    state.fog.startFraction = 0.5f;
    state.fog.rate = 4.0f;
    const GroundFogList list = FogsOf(state, 700.0f);
    Expect(list.count == 1 && list.fogs[0].older && list.fogs[0].end == 700.0f && list.fogs[0].start == 350.0f && list.fogs[0].olderPower == 4.0f, "a map without a light has its fog over the farther half of the view");

    // A fog of the rows does not depend on it.
    Place covered = NewerMap();
    AddCover(covered, FullRow(), 1.0f);
    Expect(FogsOf(covered, 100.0f).fogs[0].end == GroundFog().end, "the far clip is for the older fog alone");
}

/// The places a picture is looked at: how far, how high in the world, and whether toward the sun.
struct Sample {
    float distance;
    float height;
    float towardSun;
};

constexpr float SAMPLE_DISTANCES[] = { 3.0f, 20.0f, 100.0f, 400.0f, 1500.0f };
constexpr float SAMPLE_HEIGHTS[] = { -300.0f, 30.0f, 120.0f, 600.0f, 3000.0f };
constexpr size_t SAMPLES = std::size(SAMPLE_DISTANCES) * std::size(SAMPLE_HEIGHTS) * 2;

using Picture = std::array<GroundVector3, SAMPLES>;

float Between(float from, float to, float t) {
    return from + (to - from) * t;
}

GroundVector3 Between(const GroundVector3& from, const GroundVector3& to, float t) {
    return { Between(from.x, to.x, t), Between(from.y, to.y, t), Between(from.z, to.z, t) };
}

/// What becomes of a grey surface behind the fogs, as Ground.h says it of its fields: the shape of the way from one
/// colour to another is not that of the programs, which changes nothing for a jump.
GroundVector3 Seen(const GroundFogList& list, const Sample& at) {
    const GroundFog& first = list.fogs[0];
    GroundVector3 seen;
    float sum = 0.0f;

    for (const GroundFog& fog : list.View()) {
        sum += fog.weight;
    }

    for (const GroundFog& fog : list.View()) {
        const float h = Part((at.height - fog.height) * fog.heightRange), c = 1.0f - h;
        const float over = fog.older ? 0.0f : 1.0f - Part(((fog.heightCurve[0] * c + fog.heightCurve[1]) * c + fog.heightCurve[2]) * c + fog.heightCurve[3]);
        float left = 1.0f;

        if (!fog.older) {
            left = Between(std::exp(-fog.density * at.distance), std::exp(-fog.heightDensity * at.distance), over);
        } else if (fog.end > fog.start && fog.end > 0.0f && fog.olderPower > 0.0f) {
            left = std::pow(Part((fog.end - at.distance) / (fog.end - fog.start)), fog.olderPower);
        }

        const float way = Part((at.distance - fog.colourStart) / fog.colourDistance);
        const float cone = Part((at.towardSun - fog.sunCone) / (1.0f - fog.sunCone));
        GroundVector3 tone = Between(Between(first.nearColour, first.farColour, way), Between(first.lowNearColour, first.lowFarColour, way), over);
        tone = Between(tone, first.sunColour, fog.sunStrength * cone);
        seen = Mix(seen, 1.0f, Between(tone, { 0.5f, 0.5f, 0.5f }, left), fog.weight / sum);
    }

    return seen;
}

Picture PictureOf(const GroundFogList& list) {
    Picture picture;
    size_t at = 0;

    for (const float distance : SAMPLE_DISTANCES) {
        for (const float height : SAMPLE_HEIGHTS) {
            for (const float towardSun : { 0.0f, 1.0f }) {
                picture[at++] = Seen(list, { distance, height, towardSun });
            }
        }
    }

    return picture;
}

/// The largest difference of a colour between two pictures, from 0 to 1.
float Difference(const Picture& a, const Picture& b) {
    float most = 0.0f;

    for (size_t i = 0; i < SAMPLES; i++) {
        most = std::max({ most, std::fabs(a[i].x - b[i].x), std::fabs(a[i].y - b[i].y), std::fabs(a[i].z - b[i].z) });
    }

    return most;
}

/// What is beside the cover whose rows change.
enum class Beside { Nothing, Cover, SunnyCover, Lack };

Picture At(const LightDataRow& before, const LightDataRow& after, float t, Beside beside) {
    const float share = beside == Beside::Nothing ? 1.0f : 0.6f;
    const LightDataRow other = beside == Beside::SunnyCover ? SunnyRow() : FullRow();
    const auto near = [](const LightDataRow& row) { return Rgb((row.skyFog >> 16) & 0xFF, (row.skyFog >> 8) & 0xFF, row.skyFog & 0xFF); };
    Place state = NewerMap();
    AddCover(state, before, after, t, share);

    if (beside == Beside::Cover || beside == Beside::SunnyCover) {
        AddCover(state, other, 1.0f - share);
    }

    // The colour the state has: that of all lights together.
    state.fog.color = Vector(Mix(Between(near(before), near(after), t), share, near(other), 1.0f - share));
    return PictureOf(FogsOf(state));
}

/// The steps between two rows, and how often a step that changes much is halved: what is left of it is a jump.
constexpr uint32_t STEPS = 32;
constexpr uint32_t HALVINGS = 16;
constexpr float MUCH = 0.5f / 255.0f;

/// The largest jump of a picture while the time goes from the first row to the last one, passing the others.
float LargestJump(std::span<const LightDataRow> rows, Beside beside) {
    float jump = 0.0f;
    Picture last = At(rows[0], rows[0], 0.0f, beside);

    for (size_t pair = 0; pair + 1 < rows.size(); pair++) {
        const LightDataRow &before = rows[pair], &after = rows[pair + 1];
        Picture from = At(before, after, 0.0f, beside);
        // Between two pairs: the end of one and the start of the next are the same row.
        jump = std::max(jump, Difference(last, from));

        for (uint32_t step = 0; step < STEPS; step++) {
            float low = static_cast<float>(step) / STEPS, high = static_cast<float>(step + 1) / STEPS;
            const Picture to = At(before, after, high, beside);
            Picture atLow = from, atHigh = to;
            float left = Difference(atLow, atHigh);

            for (uint32_t halving = 0; halving < HALVINGS && left > MUCH; halving++) {
                const float middle = (low + high) / 2.0f;
                const Picture atMiddle = At(before, after, middle, beside);
                const float first = Difference(atLow, atMiddle), second = Difference(atMiddle, atHigh);
                (first > second ? high : low) = middle;
                (first > second ? atHigh : atLow) = atMiddle;
                left = std::max(first, second);
            }

            if (left > MUCH) {
                jump = std::max(jump, left);
            }

            from = to;
        }

        last = from;
    }

    return std::max(jump, Difference(last, At(rows.back(), rows.back(), 0.0f, beside)));
}

/// One step of a colour of 8 bits: under it nothing is seen.
constexpr float NO_JUMP = 1.0f / 255.0f;

/// A row with every column, and other numbers than FullRow.
LightDataRow OtherFullRow() {
    LightDataRow row = FullRow();
    row.skyFog = 0x90B0D0;
    row.endFog = 0x304050;
    row.fogHeightColor = 0xD0D0E0;
    row.endFogHeightColor = 0x102040;
    row.endFogDistance = 400.0f;
    row.fogDensity = 9.0f;
    row.fogHeight = -20.0f;
    row.fogHeightScaler = 1.0f / 80.0f;
    row.fogHeightDensity = 0.5f;
    row.sunFog = 0xFFF0A0;
    row.sunFogAngle = 0.5f;
    row.sunFogStrength = 1.0f;
    row.fogHeightCoefficients[0] = 0.0f;
    row.fogHeightCoefficients[1] = 0.0f;
    row.fogHeightCoefficients[2] = 1.0f;
    row.fogHeightCoefficients[3] = 0.0f;
    return row;
}

void LeaveOutCurve(LightDataRow& row) {
    std::fill(std::begin(row.fogHeightCoefficients), std::end(row.fogHeightCoefficients), 0.0f);
}

/// A row that leaves columns out, between two rows that have them, one after the other.
void CheckSweeps() {
    const struct {
        const char* what;
        void (*leaveOut)(LightDataRow&);
    } CASES[] = {
        { "nothing left out", [](LightDataRow&) {} },
        { "the curve left out", LeaveOutCurve },
        { "the band left out", [](LightDataRow& row) { row.fogHeightScaler = 0.0f; } },
        { "the band and its density left out", [](LightDataRow& row) { row.fogHeightScaler = row.fogHeightDensity = 0.0f; } },
        { "the density of the high places left out", [](LightDataRow& row) { row.fogHeightDensity = 0.0f; } },
        { "the density of the low places left out", [](LightDataRow& row) { row.fogDensity = 0.0f; } },
        { "all densities left out", [](LightDataRow& row) { row.fogDensity = row.fogHeightDensity = 0.0f; } },
        { "the far colour left out", [](LightDataRow& row) { row.endFog = 0; } },
        { "both far colours left out", [](LightDataRow& row) { row.endFog = row.endFogHeightColor = 0; } },
        { "the distance of the far colour left out", [](LightDataRow& row) { row.endFogDistance = 0.0f; } },
        { "the far colours and their distance left out",
            [](LightDataRow& row) {
                row.endFog = row.endFogHeightColor = 0;
                row.endFogDistance = 0.0f;
            } },
        { "the low colours left out", [](LightDataRow& row) { row.fogHeightColor = row.endFogHeightColor = 0; } },
        { "the colour of the sun left out", [](LightDataRow& row) { row.sunFog = 0; } },
        { "a cone without a width", [](LightDataRow& row) { row.sunFogAngle = 1.0f; } },
        { "the strength of the sun left out", [](LightDataRow& row) { row.sunFogStrength = 0.0f; } },
        { "all but the near colour left out",
            [](LightDataRow& row) {
                const uint32_t near = row.skyFog;
                row = LightDataRow();
                row.skyFog = near;
            } },
    };

    LightDataRow full = FullRow();
    full.sunFog = 0x80A0FF;
    full.sunFogAngle = 0.8f;
    full.sunFogStrength = 0.6f;

    for (const auto& one : CASES) {
        LightDataRow less = full, otherLess = OtherFullRow();
        one.leaveOut(less);
        one.leaveOut(otherLess);
        const LightDataRow rows[] = { full, less, OtherFullRow(), otherLess, less, full };

        for (const Beside beside : { Beside::Nothing, Beside::Cover, Beside::SunnyCover, Beside::Lack }) {
            const float jump = LargestJump(rows, beside);
            Expect(jump <= NO_JUMP, one.what);
        }
    }

    // A far colour without a distance comes with the time all the same: it is never there at once.
    LightDataRow near = full, far = full;
    near.endFog = near.endFogHeightColor = 0;
    near.endFogDistance = far.endFogDistance = 0.0f;
    Expect(Difference(At(near, far, 0.0f, Beside::Nothing), At(near, far, 1.0f / 64.0f, Beside::Nothing)) <= 1.0f / 64.0f, "a far colour without a distance comes gradually");
}

/// The fog of a room: a line from 10 to 60 yards, of one colour.
GroundFog Room(const GroundVector3& colour) {
    GroundFog fog;
    fog.older = true;
    fog.start = 10.0f;
    fog.end = 60.0f;
    fog.olderPower = 1.5f;
    fog.nearColour = fog.farColour = fog.lowNearColour = fog.lowFarColour = colour;
    return fog;
}

/// The way from the door of a room into it, and out again.
void CheckRoom() {
    LightDataRow full = OtherFullRow();
    const GroundVector3 colour = Rgb(200, 30, 60);
    const GroundFog room = Room(colour);

    for (const uint32_t covers : { 0u, 1u, 2u, 3u, 4u }) {
        // A place with as many fogs, or with the older one alone.
        Place state = NewerMap();

        for (uint32_t i = 0; i < covers; i++) {
            LightDataRow row = i % 2 ? SunnyRow() : full;
            row.fogDensity += static_cast<float>(i);
            AddCover(state, row, 1.0f / static_cast<float>(covers));
        }

        const GroundFogList place = FogsOf(state);
        const auto at = [&place, &room](float share) { return MixGroundFogs(place, room, share); };
        const Picture outside = PictureOf(place);
        const GroundFogList inside = at(1.0f);
        Expect(Difference(PictureOf(at(0.0f)), outside) == 0.0f && Difference(PictureOf(at(-1.0f)), outside) == 0.0f && Difference(PictureOf(at(NOT_A_NUMBER)), outside) == 0.0f, "at the door the fogs are those of the place");
        Expect(inside.count == 1 && inside.fogs[0].weight == 1.0f && inside.fogs[0].end == room.end && Same(inside.fogs[0].nearColour, colour) && at(2.0f).count == 1, "far from it the one of the room is alone");
        Expect(Difference(outside, PictureOf(inside)) > 0.1f, "the two are not the same");

        constexpr uint32_t PARTS = 1000;
        // Where the place has all four the smallest one leaves when the other one comes.
        const uint32_t most = std::min(place.count + 1, ModernPrograms::GROUND_MIXED_FOGS);
        float largest = 0.0f;
        bool sound = true;
        Picture last = outside;

        for (uint32_t i = 1; i <= PARTS; i++) {
            const float share = static_cast<float>(i) / PARTS;
            const GroundFogList list = at(share);
            float sum = 0.0f, older = 0.0f;

            for (const GroundFog& fog : list.View()) {
                sum += fog.weight;
                older += fog.older && fog.end == room.end ? fog.weight : 0.0f;
            }

            sound = sound && IsSound(list) && BlockIsFinite(list) && list.count <= most && (covers == 4 || (Near(sum, 1.0f) && Near(older, share)));
            const Picture now = PictureOf(list);
            largest = std::max(largest, Difference(last, now));
            last = now;
        }

        Expect(sound, "on the way: sound, with the share of the room");
        Expect(covers == 4 || largest <= 3.0f / PARTS, "on the way: no step is larger than its part of the way");
        Expect(covers != 4 || largest <= 0.2f, "on the way: a fog that leaves is a small one");
        printf("a room beside %u fogs: the largest step of %u is %.4f\n", place.count, PARTS, largest);
    }
}

/// The fogs worked out on the processor, against the rule of the programs in numbers.
void CheckSeen() {
    const GroundVector3 noSun, near = { 0.2f, 0.4f, 0.6f }, far = { 1.0f, 0.0f, 0.2f }, sun = { 1.0f, 1.0f, 0.0f };
    Expect(!SeenFogs().Hides() && SeenFogs().At({ 100.0f, 0.0f, 0.0f }, 0.0f).left == 1.0f, "without a fog all is seen");
    GroundFogList list;
    list.count = 1;
    Expect(!SeenFogs(list, noSun).Hides(), "a fog of defaults hides nothing");

    // A line, as the maps of the older files have it.
    list.fogs[0] = Room(near);
    SeenFog seen = SeenFogs(list, noSun).At({ 0.0f, 35.0f, 0.0f }, 0.0f);
    Expect(Near(seen.left, std::pow(0.5f, 1.5f)) && Near(seen.change, -1.5f * std::sqrt(0.5f) / 50.0f) && Near(seen.colour, near), "a line between two distances, with its power");
    Expect(SeenFogs(list, noSun).At({ 5.0f, 0.0f, 0.0f }, 0.0f).left == 1.0f && SeenFogs(list, noSun).At({ 80.0f, 0.0f, 0.0f }, 0.0f).left == 0.0f, "before the line and after it");

    // A density, another one over a plane, and the way of the colour.
    GroundFog fog;
    fog.density = 0.004f;
    fog.heightDensity = 0.001f;
    fog.height = 50.0f;
    fog.heightRange = 1.0f / 100.0f;
    fog.nearColour = near;
    fog.farColour = far;
    fog.lowNearColour = far;
    fog.lowFarColour = near;
    fog.colourDistance = 1000.0f;
    list.fogs[0] = fog;
    seen = SeenFogs(list, noSun).At({ 300.0f, 0.0f, 400.0f }, 0.0f);
    Expect(Near(seen.left, std::exp(-2.0f)) && Near(seen.change, -0.004f * std::exp(-2.0f)) && Near(seen.colour, Between(near, far, 0.125f)), "under the plane: the first density, the far colour by the cube of the way");
    seen = SeenFogs(list, noSun).At({ 300.0f, 0.0f, 400.0f }, 150.0f);
    Expect(Near(seen.left, std::exp(-0.5f)) && Near(seen.colour, Between(far, near, 0.5f)), "over the band: the second density and the low colours, by the way itself");

    // Held under a line by its end.
    list.fogs[0].end = 1000.0f;
    seen = SeenFogs(list, noSun).At({ 900.0f, 0.0f, 0.0f }, 150.0f);
    Expect(Near(seen.left, 0.1f / 0.7f) && Near(seen.change, -1.0f / 700.0f), "near its end a fog follows a line");

    // The sun shows where one looks at it.
    list.fogs[0].sunColour = sun;
    list.fogs[0].sunStrength = 0.5f;
    list.fogs[0].sunCone = 0.5f;
    const SeenFogs sunny(list, { -1.0f, 0.0f, 0.0f });
    Expect(Near(sunny.At({ 1000.0f, 0.0f, 0.0f }, 0.0f).colour, Between(far, sun, 0.5f)) && Near(sunny.At({ -1000.0f, 0.0f, 0.0f }, 0.0f).colour, far), "the colour of the sun is around the sun");

    // Two by their shares, with the colours of the first.
    list = {};
    list.count = 2;
    list.fogs[0] = fog;
    list.fogs[1] = Room(sun);
    list.fogs[0].weight = 1.0f;
    list.fogs[1].weight = 3.0f;
    seen = SeenFogs(list, noSun).At({ 500.0f, 0.0f, 0.0f }, 0.0f);
    Expect(Near(seen.left, 0.25f * std::exp(-2.0f)) && !Near(seen.colour, sun, 0.1f), "two fogs by their shares");

    // The slope is that of the curve.
    const SeenFogs both(list, noSun);
    constexpr float STEP = 0.25f;
    bool right = true;

    for (float distance = 1.0f; distance < 700.0f; distance += 7.3f) {
        const float slope = (both.At({ distance + STEP, 0.0f, 0.0f }, 60.0f).left - both.At({ distance - STEP, 0.0f, 0.0f }, 60.0f).left) / (2.0f * STEP);
        right = right && (Near(slope, both.At({ distance, 0.0f, 0.0f }, 60.0f).change, 2.0e-4f) || std::fabs(distance - 10.0f) < STEP * 2.0f || std::fabs(distance - 60.0f) < STEP * 2.0f);
    }

    Expect(right, "the change for a yard is that of what is left");
}

/// The line for what stands at one place, against the fogs themselves: in the view, at its side and behind the eye.
void CheckLine() {
    constexpr float CORNER = 1.4f;
    constexpr float EYE_HEIGHT = 20.0f;
    GroundFog fog;
    fog.density = 0.004f;
    GroundFogList list;
    list.count = 1;
    list.fogs[0] = fog;
    const SeenFogs fogs(list, {});
    const auto left = [](const FogLine& line, float depth) { return Part((line.end - depth) / (line.end - line.start)); };
    // An angle from the axis, and the distance.
    const auto lineAt = [&](float degrees, float distance) {
        const float angle = degrees * 3.14159265f / 180.0f;
        return fogs.LineAt({ distance * std::cos(angle), distance * std::sin(angle), 0.0f }, EYE_HEIGHT, distance * std::cos(angle), CORNER);
    };

    FogLine line = lineAt(30.0f, 100.0f);
    const float depth = 100.0f * std::cos(3.14159265f / 6.0f);
    Expect(Near(left(line, depth), std::exp(-0.4f), 1.0e-4f) && Near(left(line, depth + 1.0f), std::exp(-0.004f * (depth + 1.0f) * 100.0f / depth), 1.0e-4f), "in the view the line is the fog of the place, and its slope");

    // At 80 degrees a yard of depth is 5.8 of the way, more than anything that is seen.
    line = lineAt(80.0f, 100.0f);
    const float edge = 100.0f * std::cos(80.0f * 3.14159265f / 180.0f);
    Expect(Near(left(line, edge), std::exp(-0.004f * CORNER * edge), 1.0e-4f) && Near(left(line, edge + 10.0f), std::exp(-0.004f * CORNER * (edge + 10.0f)), 2.0e-3f), "beside the view it is the fog of the edge of the view");

    line = lineAt(150.0f, 100.0f);
    Expect(Near(left(line, 0.0f), 1.0f, 1.0e-3f) && Near(left(line, 10.0f), std::exp(-0.004f * CORNER * 10.0f), 2.0e-3f), "behind the eye it is the fog at the eye");

    float jump = 0.0f;

    for (float degrees = 0.0f; degrees < 180.0f; degrees += 0.1f) {
        for (const float at : { 1.0f, 20.0f, 100.0f }) {
            jump = std::max(jump, std::fabs(left(lineAt(degrees, 100.0f), at) - left(lineAt(degrees + 0.1f, 100.0f), at)));
        }
    }

    Expect(jump < 1.0f / 255.0f, "a view that turns: no jump");
}

/// Far ground keeps its colours while nothing changes at a few of its places. On an even slope the narrow band of a fog moves between them.
void CheckFogHeights() {
    constexpr float LOWEST = 0.0f;
    constexpr float HIGHEST = 400.0f;
    constexpr float FAR_AWAY = 4000.0f;
    const auto fogsAt = [](float height, float thickness) {
        GroundFog fog;
        fog.density = fog.heightDensity = 0.01f;
        fog.height = height;
        fog.heightRange = 1.0f / thickness;
        fog.nearColour = fog.farColour = { 0.2f, 0.3f, 0.4f };
        fog.lowNearColour = fog.lowFarColour = { 0.5f, 0.35f, 0.4f };
        GroundFogList list;
        list.count = 1;
        list.fogs[0] = fog;
        return SeenFogs(list, {});
    };
    const auto apart = [](const SeenFogs& a, const SeenFogs& b, float height) { return std::fabs(a.At({ FAR_AWAY, 0.0f, 0.0f }, height).colour.x - b.At({ FAR_AWAY, 0.0f, 0.0f }, height).colour.x); };
    const SeenFogs made = fogsAt(110.0f, 10.0f);
    float least = 1.0f;
    float most = 0.0f;

    for (const float to : { 110.2f, 111.0f, 115.0f, 130.0f, 180.0f }) {
        const SeenFogs now = fogsAt(to, 10.0f);
        float worst = 0.0f;

        for (float height = LOWEST; height <= HIGHEST; height += 0.25f) {
            worst = std::max(worst, apart(made, now, height));
        }

        // The corners, the middles of the sides and the middle of the slope.
        Expect(apart(made, now, 0.0f) + apart(made, now, 100.0f) + apart(made, now, 200.0f) + apart(made, now, 300.0f) + apart(made, now, 400.0f) == 0.0f, "nothing of the band is seen at the places that are looked at");
        const float change = HeightChange(made.Heights(), now.Heights(), LOWEST, HIGHEST);
        least = std::min(least, change - worst);
        most = std::max(most, change - worst);
    }

    Expect(least > -0.25f / 255.0f && most < 0.25f / 255.0f, "what changes on the slope between them is known from the band");
    Expect(HeightChange(made.Heights(), fogsAt(110.0f, 60.0f).Heights(), LOWEST, HIGHEST) > 0.1f, "a band that grows as well");
    Expect(HeightChange(made.Heights(), fogsAt(110.0f, 10.0f).Heights(), LOWEST, HIGHEST) == 0.0f && HeightChange(made.Heights(), fogsAt(180.0f, 10.0f).Heights(), 200.0f, HIGHEST) == 0.0f,
        "the same fogs change nothing, nor does a band the slope does not reach");
}

void Put(std::vector<std::byte>& bytes, size_t at, float value) {
    std::memcpy(bytes.data() + at, &value, sizeof(value));
}

void PutChunk(std::vector<std::byte>& file, uint32_t tag, const std::vector<std::byte>& bytes) {
    const std::array<uint32_t, 2> header = { tag, static_cast<uint32_t>(bytes.size()) };
    const auto head = std::as_bytes(std::span(header));
    file.insert(file.end(), head.begin(), head.end());
    file.insert(file.end(), bytes.begin(), bytes.end());
}

/// Files of fogs that are not whole.
void CheckFogFiles() {
    // Two balls at 100 and 200 yards, whose numbers are 0 and 0x3F800000.
    std::vector<std::byte> records(2 * ModernPrograms::FOG_FILE_BODY_BYTES);

    for (size_t i = 0; i < 2; i++) {
        const size_t at = i * ModernPrograms::FOG_FILE_BODY_BYTES;
        const std::array<std::pair<size_t, float>, 7> numbers = { { { 12, 1.0f }, { 28, 100.0f * static_cast<float>(i + 1) }, { 44 + 12, 1.0f }, { 60, 50.0f }, { 64, 50.0f }, { 0, 1.0f }, { 100, static_cast<float>(i) } } };

        for (const auto& [place, value] : numbers) {
            Put(records, at + place, value);
        }
    }

    const auto fileOf = [](const std::vector<std::byte>& bodies) {
        std::vector<std::byte> file;
        PutChunk(file, ChunkTag("MVER"), std::vector<std::byte>(4));
        PutChunk(file, ChunkTag("VFOG"), bodies);
        return file;
    };
    std::vector<std::byte> file = fileOf(records);
    ReadReport report;
    Expect(MapFogs::Read(file, report).size() == 2 && !report.reason, "a file with two bodies");

    bool refused = true;

    for (size_t size = 13; size < file.size(); size++) {
        refused = refused && MapFogs::Read(Bytes(file).first(size), report).empty() && report.reason;
    }

    Expect(refused, "a file that ends inside a chunk is refused, wherever it ends");
    Expect(MapFogs::Read(fileOf(std::vector<std::byte>(records.begin(), records.end() - 4)), report).empty() && report.reason, "bodies of another size are refused");

    // The second part of the first body, whole and one byte short.
    std::vector<std::byte> second(ModernPrograms::FOG_FILE_SECOND_BYTES);
    Put(second, 6 * sizeof(float), 0.25f);
    std::vector<std::byte> withSecond = file, withShort = file;
    PutChunk(withSecond, ChunkTag("VFE2"), second);
    second.pop_back();
    PutChunk(withShort, ChunkTag("VFE2"), second);
    const std::vector<ModernPrograms::FogBody> whole = MapFogs::Read(withSecond, report);
    const std::vector<ModernPrograms::FogBody> shorter = MapFogs::Read(withShort, report);
    Expect(whole.size() == 2 && whole[0].shadeDensity == 0.25f && whole[1].shadeDensity == ModernPrograms::FogBody().shadeDensity, "a second part goes to the body it names");
    Expect(shorter.size() == 2 && shorter[0].shadeDensity == ModernPrograms::FogBody().shadeDensity, "one that is too short goes to none");

    // A body with a number that is none is read, and no plan takes it.
    ModernPrograms::SceneFrame frame;
    frame.frame.width = 1280;
    frame.frame.height = 720;
    // Along the first axis of the world, with y up.
    frame.frame.groundToView = { { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f } };
    const auto planned = [&](const std::vector<ModernPrograms::FogBody>& bodies) {
        ModernPrograms::FogInputs inputs;
        inputs.bodies = bodies;
        return ModernPrograms::PlanFog({}, frame, { 1.0f, 1.0f }, {}, inputs, {}).bodyCount;
    };
    Expect(planned(MapFogs::Read(file, report)) == 2, "both bodies are in the plan of a view of them");

    for (const size_t place : { 12, 28, 44, 60 }) {
        std::vector<std::byte> broken = records;
        Put(broken, place, NOT_A_NUMBER);
        Expect(planned(MapFogs::Read(fileOf(broken), report)) == 1, "a body with a number that is none is left out of it, the other one is not");
    }
}

/// The level of the lit fog on a card with little memory.
void CheckFogLevels() {
    using Level = ScreenFogLevel;
    constexpr uint64_t MB = 1 << 20;
    constexpr uint64_t BUDGET = 1000 * MB;
    Level::Time now;
    ModernPrograms::FogSettings wished;
    wished.blend = ModernPrograms::FogBlend::Plain;
    Level level;
    level.Ask(wished, 1920, 1080);
    const auto bytesOf = [](const Level& of) { return ModernPrograms::FogPictureBytes(of.Settings(), 1920, 1080); };
    const uint64_t most = bytesOf(level);
    Expect(level.Fitting({ 700 * MB, BUDGET, 0 }) == 4 && !level.IsLess() && most > 140 * MB, "with room for it the level is that of the setting");

    // 10 MB are left under what the client keeps free.
    level.Take(level.Fitting({ 890 * MB, BUDGET, 0 }), now);
    ModernPrograms::FogSettings settings = level.Settings();
    Expect(level.Level() == 1 && ModernPrograms::FogSlices(settings) == 64 && settings.gridWidth == 160 && settings.gridHeight == 90 && settings.blend == ModernPrograms::FogBlend::Off
            && settings.screenFilter == ModernPrograms::FogScreenFilter::Linear && !settings.bodyShadows && bytesOf(level) < 8 * MB,
        "with 10 MB the lowest level fits, with all that goes with it");
    level.Forget();
    level.Take(level.Fitting({ 900 * MB, BUDGET, 0 }), now);
    Expect(level.Level() == 0 && !ModernPrograms::HasFog(level.Settings()), "without any there is no fog");

    // From 4 to 3 the pictures of 4 go first.
    level.Forget();
    wished.graphicsComputeEffects = 3;
    level.Ask(wished, 1920, 1080);
    Expect(level.Fitting({ 890 * MB, BUDGET, most }) == 3 && level.Fitting({ 890 * MB, BUDGET, 0 }) == 1, "the pictures that go are not counted with those that come");

    // It looks again after a while, longer each time, and comes back.
    level.Take(0, now);
    uint32_t looks = 0;

    for (uint32_t frame = 0; frame < 60 * 60; frame++) {
        now += std::chrono::milliseconds(1000 / 60);

        if (level.IsTime(now)) {
            looks++;
            level.Take(level.Higher({ 900 * MB, BUDGET, 0 }), now);
        }
    }

    Expect(looks == 5, "in a minute without room it looks five times");
    now += Level::LONGEST_WAIT;
    Expect(level.IsTime(now), "it still looks after that");

    // The client is short from 90 % of the budget on, until it is back at 80 %.
    const uint64_t third = ModernPrograms::FogPictureBytes(level.SettingsAt(3), 1920, 1080);
    Expect(level.Higher({ 500 * MB, BUDGET, 0, true }) == 0 && level.Fitting({ 500 * MB, BUDGET, 0, true }) == 3, "while the client gives memory back the fog does not go up");
    Expect(level.Higher({ 800 * MB - third, BUDGET, 0 }) == 3 && level.Higher({ 801 * MB - third, BUDGET, 0 }) == 2 && level.Fitting({ 801 * MB - third, BUDGET, 0 }) == 3,
        "it goes up as far as leaves free what ends a shortage, a first choice further");
    level.Take(2, now);
    Expect(level.Higher({ 850 * MB, BUDGET, 0 }) == 2, "and never down");
    level.Take(level.Higher({ 500 * MB, BUDGET, 0 }), now);
    Expect(level.Level() == 3 && !level.IsLess() && !level.IsTime(now + Level::LONGEST_WAIT), "with room again it is what the setting asks for, and looks no more");
    level.Refuse(now);
    Expect(level.Level() == 2 && level.Fitting({ 0, BUDGET, 0 }) == 2, "what the card refused is not asked for again");
    level.Forget();
    Expect(level.Level() == 3, "until it is forgotten");
}

void CheckRandomSweeps() {
    std::mt19937 random(863);
    const auto below = [&](uint32_t count) { return static_cast<uint32_t>(random() % count); };
    const auto number = [&](float least, float most) { return below(3) ? least + (most - least) * static_cast<float>(random() % 10001) / 10000.0f : 0.0f; };
    const auto colour = [&] { return below(3) ? static_cast<uint32_t>(random()) & 0xFFFFFF : 0; };
    float jump = 0.0f;

    for (uint32_t round = 0; round < 400; round++) {
        LightDataRow rows[5];

        for (LightDataRow& row : rows) {
            row.skyFog = colour();
            row.endFog = colour();
            row.fogHeightColor = colour();
            row.endFogHeightColor = colour();
            row.sunFog = colour();
            row.endFogDistance = number(100.0f, 5000.0f);
            row.fogDensity = number(0.5f, 40.0f);
            row.fogHeight = number(-300.0f, 1000.0f);
            row.fogHeightScaler = number(0.0005f, 0.02f);
            row.fogHeightDensity = number(0.5f, 40.0f);
            row.sunFogAngle = below(4) ? number(-0.5f, 0.98f) : 1.0f;
            row.sunFogStrength = number(0.1f, 1.0f);

            if (below(3)) {
                const float straight = number(0.0f, 1.0f);
                row.fogHeightCoefficients[1] = straight;
                row.fogHeightCoefficients[2] = 1.0f - straight;
            }
        }

        jump = std::max(jump, LargestJump(rows, static_cast<Beside>(round % 4)));
    }

    Expect(jump <= NO_JUMP, "random rows, one after the other: no jump");
}

/// States made at random, half of their numbers from the ends of what a float holds.
void CheckAnyState() {
    std::mt19937 random(20261224);
    const float ends[] = { 0.0f, -0.0f, 1.0f, -1.0f, SMALLEST, -SMALLEST, 1.0e-30f, 1.0e30f, LARGEST, -LARGEST, INFINITE, -INFINITE, NOT_A_NUMBER };
    const auto below = [&](uint32_t count) { return static_cast<uint32_t>(random() % count); };
    const auto part = [&] { return static_cast<float>(random() % 10001) / 10000.0f; };
    const auto number = [&](float most) { return below(2) ? ends[below(std::size(ends))] : part() * most; };
    uint32_t unsound = 0, covered = 0, mixed = 0;

    for (uint32_t round = 0; round < 200000; round++) {
        LightState state;
        LightDataRow rows[8];
        state.newerMap = below(16) != 0;
        state.liquidLight = below(16) == 0;
        state.overrideLight = below(16) == 0;
        state.fog.color = C3Vector(number(1.0f), number(1.0f), number(1.0f));
        state.fog.end = number(3000.0f);
        state.fog.startFraction = number(1.0f);
        state.fog.rate = number(7.0f);
        state.coverCount = below(8) ? below(LightState::COVERS + 1) : random();

        for (LightCover& cover : state.covers) {
            cover.hasData = below(8) != 0;
            cover.share = below(4) ? part() / 4.0f : number(1.0f);
            cover.before = below(16) ? &rows[below(std::size(rows))] : nullptr;
            cover.after = below(16) ? &rows[below(std::size(rows))] : nullptr;
            cover.t = below(4) ? part() : number(2.0f);
        }

        for (LightDataRow& row : rows) {
            for (uint32_t* colour : { &row.skyFog, &row.endFog, &row.sunFog, &row.fogHeightColor, &row.endFogHeightColor }) {
                *colour = below(4) ? random() : 0;
            }

            for (float* value : { &row.fogEnd, &row.fogScaler, &row.fogDensity, &row.fogHeight, &row.fogHeightScaler, &row.fogHeightDensity, &row.fogZScalar, &row.mainFogStartDist, &row.mainFogEndDist, &row.sunFogAngle,
                     &row.endFogDistance, &row.fogStartOffset, &row.sunFogStrength, &row.fogHeightCoefficients[0], &row.fogHeightCoefficients[1], &row.fogHeightCoefficients[2], &row.fogHeightCoefficients[3],
                     &row.mainFogCoefficients[0], &row.heightDensityFogCoefficients[0] }) {
                *value = number(100.0f);
            }
        }

        const GroundFogList list = FogsOf(state, number(3000.0f));
        unsound += !IsSound(list) || !BlockIsFinite(list);
        const SeenFog seen = SeenFogs(list, { 0.0f, 0.6f, -0.8f }).At({ 120.0f, -300.0f, 40.0f }, 90.0f);
        const float numbers[] = { seen.change, seen.colour.x, seen.colour.y, seen.colour.z };
        unsound += !(seen.left >= 0.0f && seen.left <= 1.0001f) || !std::ranges::all_of(numbers, [](float number) { return std::isfinite(number); });
        covered += !list.fogs[0].older;
        mixed += list.count == 4;
    }

    Expect(unsound == 0, "every number of any state is finite and in its range");
    Expect(covered > 50000 && mixed > 50000, "the random states reach the mixes");
}

/// The plants of a chunk that has all of it: two layers, a hole, an empty cell, a doodad that is not known and a steep part. The number
/// is that of the list as it is: another one means that plants moved on the maps.
void CheckPlants() {
    std::vector<float> heights(ModernPrograms::GRASS_CHUNK_VERTICES);

    for (size_t i = 0; i < heights.size(); i++) {
        heights[i] = i % 17 == 4 ? 9.0f : static_cast<float>(i % 7) * 0.125f;
    }

    GroundCover::Effect meadow = { .density = 12, .doodads = { { { true, 0.5f, 1.5f }, { true, 0.75f, 1.0f }, { false }, { true } } }, .weights = { 50.0f, 25.0f, 15.0f, 10.0f } };
    GroundCover::Effect moss = { .density = 0, .doodads = { { { true, 0.25f, 0.5f } } }, .weights = { 1.0f } };
    GroundCover cover;
    cover.effects = { &meadow, &moss };
    cover.layers[3].fill(1);
    cover.holes[1] = 0x20;
    cover.empty[6] = 0x03;

    ModernPrograms::GrassChunk chunk;
    chunk.column = 517;
    chunk.row = 498;
    chunk.heights = heights;
    std::vector<ModernPrograms::GrassPlant> plants;
    SetGroundPlants(chunk, cover, 256, plants);
    uint64_t hash = 0xCBF29CE484222325;

    for (const ModernPrograms::GrassPlant& plant : plants) {
        const std::array<uint32_t, 8> numbers = { plant.row, plant.column, plant.doodad, plant.density, std::bit_cast<uint32_t>(plant.down), std::bit_cast<uint32_t>(plant.across), std::bit_cast<uint32_t>(plant.turn),
            std::bit_cast<uint32_t>(plant.size) };

        for (const uint32_t number : numbers) {
            hash = (hash ^ number) * 0x100000001B3;
        }
    }

    Expect(plants.size() == 1972 && hash == 0x974C6DEC09AB1D32, "the plants of a chunk are where they were");

    std::vector<ModernPrograms::GrassPlant> first;
    SetGroundPlants(chunk, cover, 256, first, 64);
    const auto isSame = [](const ModernPrograms::GrassPlant& a, const ModernPrograms::GrassPlant& b) { return a.density == b.density && a.down == b.down && a.across == b.across && a.turn == b.turn && a.size == b.size; };
    Expect(!first.empty() && first.size() < plants.size() && plants[first.size()].density >= 64 && std::equal(first.begin(), first.end(), plants.begin(), isSame), "the first of them alone are the same ones");
}

/// One place of the stored shadow is set, in files of all four sizes.
void CheckStoredShadow() {
    for (uint32_t shift = 0; shift < 4; shift++) {
        const uint32_t side = 64u >> shift;
        const float step = ModernPrograms::GRASS_CHUNK_SIDE / static_cast<float>(side);
        const uint32_t row = side - 1;
        const uint32_t column = side / 2 + 1;
        std::vector<uint8_t> shadow(side * side / 8);
        shadow[(row * side + column) / 8] = static_cast<uint8_t>(1u << (column % 8));
        const float down = (static_cast<float>(row) + 0.5f) * step;
        const float across = (static_cast<float>(column) + 0.5f) * step;
        Expect(IsInStoredShadow(shadow.data(), shift, down, across), "a plant finds the shadow of its place, whatever the size of the file's");
        Expect(!IsInStoredShadow(shadow.data(), shift, across, down) && !IsInStoredShadow(shadow.data(), shift, down, across + step) && !IsInStoredShadow(shadow.data(), shift, down - step, across),
            "and none beside it");
        Expect(IsInStoredShadow(shadow.data(), shift, 1000.0f, across) && !IsInStoredShadow(shadow.data(), shift, -1.0f, -1.0f), "a place outside of the chunk is held inside");
    }

    Expect(!IsInStoredShadow(nullptr, 0, 1.0f, 1.0f), "without one nothing is in it");
}

/// The grass when the card refuses it its memory. The clock starts again at 0 during the first hold.
void CheckGrassRoom() {
    constexpr uint32_t START = 0xFFFFFF00;
    constexpr uint32_t SHORT = GrassRoom::SHORT_HOLD;
    constexpr uint32_t LONG = GrassRoom::FIRST_HOLD;

    // How long a hold that starts now lasts.
    const auto measure = [](GrassRoom room, uint32_t now) {
        uint32_t time = 0;

        while (time <= GrassRoom::LONGEST_HOLD && room.IsHeld(now + time)) {
            time += SHORT / 2;
        }

        return time;
    };

    GrassRoom room;
    Expect(!room.IsHeld(START) && room.MostPlants(1000) == GrassRoom::MOST_PLANTS, "nothing is held and all is kept as long as nothing is refused");
    room.RefusePlants(START, 1000, false);
    Expect(measure(room, START) == SHORT, "the card is soon asked again after a first refusal");
    room.RefusePlants(START, 1000, true);
    Expect(measure(room, START) == SHORT, "or once plants went");
    room.RefusePlants(START, 1000, false);
    Expect(measure(room, START) == LONG, "and much later when none could");
    room.RefusePlants(START, 1000, false);
    Expect(measure(room, START) == 2 * LONG, "twice as long the next time");

    room.Shorten(START);
    room.Shorten(START + SHORT / 2);
    Expect(measure(room, START) == SHORT, "plants that go end a long hold soon, and do not put off a short one");
    room.RefusePlants(START, 1000, false);
    room.Accept(START, false);
    Expect(measure(room, START) == 4 * LONG, "a view that lacks some changes nothing for the others");
    room.Accept(START, true);
    Expect(measure(room, START) == SHORT, "one with all of them ends the hold soon");
    room.RefusePlants(START, 1000, false);
    Expect(measure(room, START) == SHORT, "and the next refusal is a first one");
    room.RefusePlants(START, 1000, false);
    Expect(measure(room, START) == LONG, "with the first of the long holds after it");

    Expect(room.MostPlants(100) == 750 && room.MostPlants(900) == 950 && room.MostPlants(1200) == 1200, "a refusal says how many are kept, never fewer than the view has");
    room.RefusePlants(START, 0, false);
    Expect(room.MostPlants(100) == 750, "an empty card says nothing about it");
    room.ForgetLimit();
    Expect(room.MostPlants(100) == GrassRoom::MOST_PLANTS, "it is void with the memory");

    GrassRoom view;
    view.RefuseView(START);
    Expect(view.IsHeld(START) && view.IsViewHeld() && measure(view, START) == SHORT, "a view that is refused is soon asked for again");
    view.IsHeld(START + SHORT);
    Expect(!view.IsViewHeld(), "and is not held any longer");
    view.RefuseView(START);
    Expect(measure(view, START) == LONG, "refused again it waits long");
    view.Accept(START, false);
    view.RefuseView(START);
    Expect(measure(view, START) == SHORT, "but not when one was drawn between the two");
}

} // namespace

int main() {
    CheckOneCover();
    CheckColumnsNotGiven();
    CheckSun();
    CheckTwoCovers();
    CheckOlderBesideCovers();
    CheckNoDensity();
    CheckMoreThanFour();
    CheckSeen();
    CheckLine();
    CheckFogHeights();
    CheckFogFiles();
    CheckFogLevels();
    CheckOlderAlone();
    CheckTimes();
    CheckFarClip();
    CheckSweeps();
    CheckRoom();
    CheckRandomSweeps();
    CheckAnyState();
    CheckPlants();
    CheckStoredShadow();
    CheckGrassRoom();
    printf("%u checks, %u failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
