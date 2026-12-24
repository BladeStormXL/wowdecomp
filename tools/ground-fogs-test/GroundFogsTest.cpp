// Checks MakeGroundFogs on states made here: which fogs a place has, their order and weights, the units and the
// neutral values of their numbers, the colours of the first one, and that no number is ever not finite.
//
//   GroundFogsTest
//
// Returns 0 when every check holds, 1 when one fails.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <source_location>
#include "game/world/lighting/LightState.h"
#include "game/world/terrain/GroundFogs.h"

namespace {

using DayNight::LightCover;
using DayNight::LightState;
using ModernPrograms::GroundFog;
using ModernPrograms::GroundVector3;

namespace Column = DayNight::LightColumn;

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

/// Sets the bits of the fog columns that are not 0, as the reader of the rows does.
void Tell(LightCover& cover) {
    const LightDataRow& row = cover.data;
    const auto tell = [&](bool given, uint64_t column) { cover.given |= given ? column : 0; };
    cover.given = 0;
    tell(row.skyFog & 0xFFFFFF, Column::SKY_FOG);
    tell(row.endFog & 0xFFFFFF, Column::END_FOG);
    tell(row.sunFog & 0xFFFFFF, Column::SUN_FOG);
    tell(row.fogHeightColor & 0xFFFFFF, Column::FOG_HEIGHT_COLOR);
    tell(row.endFogHeightColor & 0xFFFFFF, Column::END_FOG_HEIGHT_COLOR);
    tell(row.fogEnd != 0.0f, Column::FOG_END);
    tell(row.fogScaler != 0.0f, Column::FOG_SCALER);
    tell(row.fogDensity != 0.0f, Column::FOG_DENSITY);
    tell(row.fogHeight != 0.0f, Column::FOG_HEIGHT);
    tell(row.fogHeightScaler != 0.0f, Column::FOG_HEIGHT_SCALER);
    tell(row.fogHeightDensity != 0.0f, Column::FOG_HEIGHT_DENSITY);
    tell(row.fogZScalar != 0.0f, Column::FOG_Z_SCALAR);
    tell(row.mainFogStartDist != 0.0f, Column::MAIN_FOG_START_DIST);
    tell(row.mainFogEndDist != 0.0f, Column::MAIN_FOG_END_DIST);
    tell(row.sunFogAngle != 0.0f, Column::SUN_FOG_ANGLE);
    tell(row.endFogDistance != 0.0f, Column::END_FOG_DISTANCE);
    tell(row.fogStartOffset != 0.0f, Column::FOG_START_OFFSET);
    tell(row.sunFogStrength != 0.0f, Column::SUN_FOG_STRENGTH);
    tell(row.fogHeightCoefficients[0] != 0.0f || row.fogHeightCoefficients[1] != 0.0f || row.fogHeightCoefficients[2] != 0.0f || row.fogHeightCoefficients[3] != 0.0f, Column::FOG_HEIGHT_COEFFICIENTS);
    tell(row.mainFogCoefficients[0] != 0.0f || row.mainFogCoefficients[1] != 0.0f || row.mainFogCoefficients[2] != 0.0f || row.mainFogCoefficients[3] != 0.0f, Column::MAIN_FOG_COEFFICIENTS);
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

void AddCover(LightState& state, const LightDataRow& row, float share) {
    LightCover& cover = state.covers[state.coverCount++];
    cover.hasData = true;
    cover.share = share;
    cover.data = row;
    Tell(cover);
}

/// A state of a newer map without covers. Its fog is a line from 200 to 1000 yards.
LightState NewerMap() {
    LightState state;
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
    LightState state = NewerMap();
    AddCover(state, FullRow(), 1.0f);
    const GroundFogList list = MakeGroundFogs(state);
    const GroundFog& fog = list.fogs[0];
    const GroundFog neutral;

    Expect(list.count == 1 && list.View().size() == 1 && !fog.older && fog.weight == 1.0f, "one cover with the whole place is one fog");
    Expect(Same(fog.nearColour, Rgb(0x5F, 0x4C, 0x5A)) && Same(fog.farColour, Rgb(0x76, 0x52, 0x43)), "one cover: the near and the far colour of its row, not one bit away");
    Expect(Same(fog.lowNearColour, Rgb(0x83, 0x5B, 0x3A)) && Same(fog.lowFarColour, Rgb(0x85, 0x68, 0x5C)), "one cover: the two low colours of its row");
    Expect(Near(fog.density, 0.003f, 1.0e-9f) && Near(fog.heightDensity, 0.0015f, 1.0e-9f), "the densities are for a yard");
    Expect(fog.height == 50.0f && fog.heightRange == 1.0f / 300.0f, "the plane and the band");
    Expect(fog.colourDistance == 2000.0f && fog.colourStart == 0.0f, "the distance of the far colour");
    Expect(fog.heightCurve == std::array<float, 4>{ 0.00255f, 0.50607f, 0.36676f, 0.11429f }, "the curve of the height");
    Expect(fog.sunStrength == 0.0f && fog.sunCone == 0.0f, "a sun without a colour is no sun, whatever its strength and its cone");
    Expect(fog.start == 0.0f && fog.end == neutral.end && fog.offset == 0.0f && fog.heightSlack == 0.0f && fog.endShare == 1.0f && fog.endFar == 1.0f && fog.endNear == 0.0f, "the rest is neutral");
    Expect(IsSound(list) && BlockIsFinite(list), "one cover: sound");

    // A share that lacks only the rounding, on either side of 1.
    state.covers[0].share = 0.99999f;
    Expect(MakeGroundFogs(state).count == 1 && Same(MakeGroundFogs(state).fogs[0].farColour, Rgb(0x76, 0x52, 0x43)), "rounding makes no fog and changes no colour");
    state.covers[0].share = 1.00001f;
    Expect(MakeGroundFogs(state).count == 1 && MakeGroundFogs(state).fogs[0].weight == 1.0f, "a share is never above 1");
}

void CheckColumnsNotGiven() {
    LightState state = NewerMap();
    LightDataRow row;
    row.skyFog = 0x102030;
    row.fogDensity = 1000.0f;
    AddCover(state, row, 1.0f);
    const GroundFog neutral;
    GroundFog fog = MakeGroundFogs(state).fogs[0];
    Expect(fog.density == 1.0f, "a density of 1000 is 1 for a yard");
    Expect(fog.heightCurve == neutral.heightCurve && fog.heightRange == 0.0f && fog.height == 0.0f && fog.heightDensity == 0.0f && fog.colourDistance == neutral.colourDistance && fog.end == neutral.end,
        "columns that are not given are neutral");
    Expect(Same(fog.farColour, Rgb(0x10, 0x20, 0x30)) && Same(fog.lowNearColour, fog.nearColour) && Same(fog.lowFarColour, fog.nearColour), "the near colour stands for the others");

    // A bit that is not set, with a number left in the row: the bit tells.
    state.covers[0].data = FullRow();
    state.covers[0].given = Column::SKY_FOG;
    fog = MakeGroundFogs(state).fogs[0];
    Expect(fog.density == 0.0f && fog.heightRange == 0.0f && fog.height == 0.0f && fog.colourDistance == 1.0f && fog.heightCurve == neutral.heightCurve && Same(fog.farColour, Rgb(0x5F, 0x4C, 0x5A)), "the bit of a column decides, not its number");

    // The colours that stand for one another.
    const auto colours = [&](uint32_t endFog, uint32_t low, uint32_t lowFar) {
        LightDataRow part;
        part.skyFog = 0x010101;
        part.endFog = endFog;
        part.fogHeightColor = low;
        part.endFogHeightColor = lowFar;
        state.covers[0].data = part;
        Tell(state.covers[0]);
        return MakeGroundFogs(state).fogs[0];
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
    state.covers[0].data = row;
    Tell(state.covers[0]);
    fog = MakeGroundFogs(state).fogs[0];
    Expect(fog.density == 1.0f && fog.heightDensity == 0.0f && fog.heightRange == 0.0f && fog.colourDistance == 1.0f && fog.height == -4000.0f, "signs");
    row = FullRow();
    row.fogDensity = -5.0f;
    state.covers[0].data = row;
    Tell(state.covers[0]);
    fog = MakeGroundFogs(state).fogs[0];
    Expect(!fog.older && fog.density == 0.0f && Near(fog.heightDensity, 0.0015f), "a density under 0 is none");

    // The columns whose use is not known change nothing.
    LightDataRow known = FullRow(), more = FullRow();
    more.fogEnd = 40.0f;
    more.fogScaler = -0.01f;
    more.fogStartOffset = 100.0f;
    more.fogZScalar = 2000.0f;
    more.mainFogStartDist = 2000.0f;
    more.mainFogEndDist = 10.0f;
    more.mainFogCoefficients[1] = 1.0f;
    state.covers[0].data = known;
    Tell(state.covers[0]);
    const GroundFog a = MakeGroundFogs(state).fogs[0];
    state.covers[0].data = more;
    Tell(state.covers[0]);
    const GroundFog b = MakeGroundFogs(state).fogs[0];
    Expect(a.start == b.start && a.end == b.end && a.offset == b.offset && a.colourStart == b.colourStart && a.heightSlack == b.heightSlack && a.endFar == b.endFar && a.endNear == b.endNear && a.endShare == b.endShare &&
            a.endCurve == b.endCurve && a.endLowCurve == b.endLowCurve,
        "a column whose use is not known leaves its value neutral");
}

void CheckSun() {
    LightState state = NewerMap();
    AddCover(state, SunnyRow(), 1.0f);
    GroundFog fog = MakeGroundFogs(state).fogs[0];
    Expect(fog.sunCone == 0.866f && fog.sunStrength == 0.5f && Same(fog.sunColour, Rgb(0xFF, 0xC0, 0x80)), "the sun of a row");
    state.covers[0].data.sunFogAngle = 1.0f;
    Expect(MakeGroundFogs(state).fogs[0].sunStrength == 0.0f && MakeGroundFogs(state).fogs[0].sunCone == 0.0f, "a cone that starts at 1 has no width");
    state.covers[0].data.sunFogAngle = 0.0f;
    Tell(state.covers[0]);
    Expect(MakeGroundFogs(state).fogs[0].sunStrength == 0.5f && MakeGroundFogs(state).fogs[0].sunCone == 0.0f, "a cone of 0 is a value");

    // Beside a cover without a sun: the colour is not darkened, and each keeps its own strength.
    LightState two = NewerMap();
    AddCover(two, FullRow(), 0.75f);
    AddCover(two, SunnyRow(), 0.25f);
    GroundFogList list = MakeGroundFogs(two);
    Expect(list.count == 2 && Near(list.fogs[0].sunColour, Rgb(0xFF, 0xC0, 0x80)) && list.fogs[0].sunStrength == 0.0f && list.fogs[1].sunStrength == 0.5f && list.fogs[1].sunCone == 0.866f, "the first fog has the colour of the sun of the second");

    // Two suns: by share and strength. 0.75 x 1 and 0.25 x 0.5 are 6 parts and 1.
    LightDataRow red = SunnyRow();
    red.sunFog = 0xFF0000;
    red.sunFogStrength = 1.0f;
    two.covers[0].data = red;
    Tell(two.covers[0]);
    list = MakeGroundFogs(two);
    Expect(Near(list.fogs[0].sunColour, Mix(Rgb(0xFF, 0, 0), 6.0f / 7.0f, Rgb(0xFF, 0xC0, 0x80), 1.0f / 7.0f)), "two suns are blended by how much they show");
}

void CheckTwoCovers() {
    const LightDataRow full = FullRow(), sunny = SunnyRow();
    LightState state = NewerMap();
    // The covers come in any order: the larger share is the second here.
    AddCover(state, sunny, 0.25f);
    AddCover(state, full, 0.75f);
    const GroundFogList list = MakeGroundFogs(state);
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
    const GroundFogList one = MakeGroundFogs(state);
    Expect(one.count == 1 && Same(one.fogs[0].nearColour, Rgb(0x5F, 0x4C, 0x5A)) && one.fogs[0].weight == 1.0f, "a hidden cover and one without rows are left out");
}

void CheckOlderBesideCovers() {
    const GroundVector3 near = Rgb(0x5F, 0x4C, 0x5A), far = Rgb(0x76, 0x52, 0x43), other = Rgb(200, 30, 60);
    LightState state = NewerMap();
    AddCover(state, FullRow(), 0.75f);
    state.fog.color = Vector(Mix(near, 0.75f, other, 0.25f));
    GroundFogList list = MakeGroundFogs(state);
    Expect(list.count == 2 && !list.fogs[0].older && list.fogs[1].older && Near(list.fogs[1].weight, 0.25f), "what the shares lack is an older fog");
    Expect(Near(list.fogs[1].start, 200.0f, 1.0e-3f) && list.fogs[1].end == 1000.0f && list.fogs[1].olderPower == 2.5f && list.fogs[1].sunStrength == 0.0f, "the line and the power of the older fog");
    Expect(Near(list.fogs[0].nearColour, Mix(near, 0.75f, other, 0.25f)), "with an older fog the near colour is the one of the state");
    Expect(Near(list.fogs[0].farColour, Mix(far, 0.75f, other, 0.25f)), "the far colour takes the part of the other lights in");
    Expect(Near(list.fogs[0].lowFarColour, Mix(Rgb(0x85, 0x68, 0x5C), 0.75f, other, 0.25f)), "so does the low far colour");

    // The older fog is the stronger one: it is first, and still holds the colours of the covers.
    state.covers[0].share = 0.25f;
    state.fog.color = Vector(Mix(near, 0.25f, other, 0.75f));
    list = MakeGroundFogs(state);
    Expect(list.count == 2 && list.fogs[0].older && Near(list.fogs[0].weight, 0.75f) && !list.fogs[1].older, "the older fog is first when its share is the larger one");
    Expect(Near(list.fogs[0].nearColour, Mix(near, 0.25f, other, 0.75f)) && Near(list.fogs[0].farColour, Mix(far, 0.25f, other, 0.75f)) && Near(list.fogs[0].lowNearColour, Mix(Rgb(0x83, 0x5B, 0x3A), 0.25f, other, 0.75f)),
        "an older fog that is first holds the far and the low colours of the others");
    Expect(list.fogs[0].colourStart >= 1.0e6f, "an older fog keeps to the near colour of the mix");

    // A blended colour the covers alone go past: the rest is at the end of its range, no further.
    state.covers[0].share = 0.9f;
    state.fog.color = C3Vector(0.0f, 0.0f, 1.0f);
    list = MakeGroundFogs(state);
    Expect(Near(list.fogs[0].nearColour, { near.x * 0.9f, near.y * 0.9f, near.z * 0.9f + 0.1f }) && IsSound(list), "a colour the shares cannot give stays in its range");

    // The part of the others goes to 0 without a step.
    state.covers[0].share = 0.997f;
    const GroundVector3 little = MakeGroundFogs(state).fogs[0].nearColour;
    state.covers[0].share = 0.9999f;
    const GroundFogList none = MakeGroundFogs(state);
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
            LightState state = NewerMap();
            thin.fogEnd = end;
            AddCover(state, thin, share);
            const GroundFogList list = MakeGroundFogs(state);
            const GroundFog& fog = list.fogs[0];
            Expect(list.count == 1 && fog.older && fog.weight == 1.0f && Near(fog.start, 200.0f, 1.0e-3f) && fog.end == 1000.0f && fog.olderPower == 2.5f, "a cover without a density: the older fog alone");
            Expect(Same(fog.nearColour, near) && Same(fog.farColour, far), "a cover without a density keeps its colours");
        }
    }

    // Beside a cover with a density: the colours are those of the same place when both have one.
    LightState state = NewerMap();
    AddCover(state, SunnyRow(), 0.25f);
    AddCover(state, FullRow(), 0.75f);
    const GroundFogList both = MakeGroundFogs(state);
    state.covers[1].data = thin;
    Tell(state.covers[1]);
    GroundFogList list = MakeGroundFogs(state);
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
    list = MakeGroundFogs(state);
    Expect(list.count == 2 && list.fogs[0].older && Near(list.fogs[0].weight, 0.7f) && Near(list.fogs[1].weight, 0.3f), "one older fog for the cover without a density and for the lack");
    Expect(Near(list.fogs[0].nearColour, blended) && Near(list.fogs[0].farColour, Mix(Mix(sunnyFar, 0.3f, far, 0.5f), 1.0f, other, 0.2f)), "the lack alone gives the colour of the other lights");

    // Alone beside a lack.
    state.covers[0].share = 0.0f;
    state.fog.color = Vector(Mix(near, 0.5f, other, 0.5f));
    list = MakeGroundFogs(state);
    Expect(list.count == 1 && list.fogs[0].older && list.fogs[0].weight == 1.0f && Near(list.fogs[0].nearColour, Mix(near, 0.5f, other, 0.5f)), "without any density the older fog is alone beside a lack too");

    // A density of the high places alone is a fog over a band, and none without one.
    state = NewerMap();
    LightDataRow high = FullRow();
    high.fogDensity = 0.0f;
    AddCover(state, high, 1.0f);
    list = MakeGroundFogs(state);
    Expect(list.count == 1 && !list.fogs[0].older && list.fogs[0].density == 0.0f && Near(list.fogs[0].heightDensity, 0.0015f), "a density of the high places alone is a fog of its own");
    state.covers[0].data.fogHeightScaler = 0.0f;
    Tell(state.covers[0]);
    Expect(MakeGroundFogs(state).fogs[0].older, "a density of the high places without a band draws nothing");
}

void CheckMoreThanFour() {
    LightState state = NewerMap();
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

    GroundFogList list = MakeGroundFogs(state);
    const auto is = [&](uint32_t fog, uint32_t cover) { return list.fogs[fog].weight == shares[cover] && Near(list.fogs[fog].density, static_cast<float>(cover + 1) / 1000.0f, 1.0e-7f); };
    Expect(list.count == 4 && is(0, 1) && is(1, 3) && is(2, 5) && is(3, 4), "six covers: the four with the largest shares, equal ones in the order they came");
    Expect(Near(list.fogs[0].nearColour, near), "the colours of the place count the covers that have no fog too");

    // Four covers and a small lack: the older fog is the one left out. A large lack takes the place of a cover.
    state.coverCount = 4;
    const float near1[4] = { 0.3f, 0.3f, 0.2f, 0.15f }, wide[4] = { 0.1f, 0.3f, 0.05f, 0.15f };

    for (uint32_t i = 0; i < 4; i++) {
        state.covers[i].share = near1[i];
    }

    list = MakeGroundFogs(state);
    Expect(list.count == 4 && !list.fogs[0].older && !list.fogs[1].older && !list.fogs[2].older && !list.fogs[3].older, "a small lack beside four covers is left out");

    for (uint32_t i = 0; i < 4; i++) {
        state.covers[i].share = wide[i];
    }

    list = MakeGroundFogs(state);
    Expect(list.count == 4 && list.fogs[0].older && Near(list.fogs[0].weight, 0.4f) && list.fogs[3].weight == 0.1f, "a large lack takes the place of the least cover");

    // More covers than the state has room for: the count is not trusted.
    state.coverCount = 1000;
    Expect(IsSound(MakeGroundFogs(state)), "a count past the covers");
}

void CheckOlderAlone() {
    LightState state = NewerMap();
    Expect(IsOlderAlone(MakeGroundFogs(state)), "no cover: the older fog alone");
    AddCover(state, FullRow(), 1.0f);
    Expect(!IsOlderAlone(MakeGroundFogs(state)), "a cover is used");
    state.newerMap = false;
    Expect(IsOlderAlone(MakeGroundFogs(state)), "a map of the 3.3.5 tables: the older fog alone");
    state.newerMap = true;
    state.liquidLight = true;
    Expect(IsOlderAlone(MakeGroundFogs(state)), "the light of a liquid: the older fog alone");
    state.liquidLight = false;
    state.overrideLight = true;
    Expect(IsOlderAlone(MakeGroundFogs(state)), "a set that takes the place of the light: the older fog alone");
    state.overrideLight = false;
    state.covers[0].share = 0.0f;
    Expect(IsOlderAlone(MakeGroundFogs(state)), "shares of 0: the older fog alone");
    state.covers[0].share = NOT_A_NUMBER;
    Expect(IsOlderAlone(MakeGroundFogs(state)), "a share that is no number is 0");
    state.covers[0].share = 1.0f;
    state.covers[0].hasData = false;
    Expect(IsOlderAlone(MakeGroundFogs(state)), "a cover without rows: the older fog alone");

    // A fog that starts behind the eye, then ends that are none. Without an end above 0 the older fog draws nothing.
    state = NewerMap();
    state.fog.startFraction = -0.5f;
    Expect(MakeGroundFogs(state).fogs[0].start == -500.0f, "a start behind the eye");

    for (const float end : { 0.0f, INFINITE, -INFINITE, NOT_A_NUMBER }) {
        state.fog.end = end;
        const GroundFogList list = MakeGroundFogs(state);
        Expect(list.count == 1 && list.fogs[0].older && list.fogs[0].end == 0.0f && IsSound(list) && BlockIsFinite(list), "an end of 0 or without a number draws nothing");
    }

    // The state before the first frame.
    const GroundFogList first = MakeGroundFogs(LightState());
    Expect(first.count == 1 && first.fogs[0].older && first.fogs[0].end == 0.0f && IsSound(first) && BlockIsFinite(first), "the state before the first frame");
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
            LightDataRow& row = cover.data;

            for (uint32_t* colour : { &row.skyFog, &row.endFog, &row.sunFog, &row.fogHeightColor, &row.endFogHeightColor }) {
                *colour = below(4) ? random() : 0;
            }

            for (float* value : { &row.fogEnd, &row.fogScaler, &row.fogDensity, &row.fogHeight, &row.fogHeightScaler, &row.fogHeightDensity, &row.fogZScalar, &row.mainFogStartDist, &row.mainFogEndDist, &row.sunFogAngle,
                     &row.endFogDistance, &row.fogStartOffset, &row.sunFogStrength, &row.fogHeightCoefficients[0], &row.fogHeightCoefficients[1], &row.fogHeightCoefficients[2], &row.fogHeightCoefficients[3],
                     &row.mainFogCoefficients[0], &row.heightDensityFogCoefficients[0] }) {
                *value = number(100.0f);
            }

            Tell(cover);

            // Bits that do not go with the numbers, now and then.
            if (below(8) == 0) {
                cover.given = static_cast<uint64_t>(random()) << 32 | random();
            }
        }

        const GroundFogList list = MakeGroundFogs(state);
        unsound += !IsSound(list) || !BlockIsFinite(list);
        covered += !list.fogs[0].older;
        mixed += list.count == 4;
    }

    Expect(unsound == 0, "every number of any state is finite and in its range");
    Expect(covered > 50000 && mixed > 50000, "the random states reach the mixes");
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
    CheckOlderAlone();
    CheckAnyState();
    printf("%u checks, %u failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
