#include "game/world/terrain/GroundFogs.h"

#include <algorithm>
#include <cmath>
#include "game/world/lighting/LightState.h"

// See GroundFogs.h.

namespace {

using ModernPrograms::GROUND_MIXED_FOGS;
using ModernPrograms::GroundFog;
using ModernPrograms::GroundVector3;

namespace Column = DayNight::LightColumn;

/// The rows give a density for this many yards, the programs take it for one.
constexpr float YARDS_OF_A_DENSITY = 1000.0f;
/// A share under this moves a colour by less than half of a step of 1/255: it is rounding, not a light.
constexpr float LEAST_LACK = 0.5f / 255.0f;

/// The five colours of a fog, and how much of the mix has a sun in its fog.
struct FogColours {
    GroundVector3 near;
    GroundVector3 far;
    GroundVector3 lowNear;
    GroundVector3 lowFar;
    GroundVector3 sun;
    /// The strength of the sun; in a blend the sum of the strengths, each by its share. 0: `sun` is no colour.
    double sunStrength = 0.0;
};

/// A cover, or the older fog, in the choice of the fogs that are kept.
struct FogPart {
    float share = 0.0f;
    /// The number of the cover; that of the older fog is the number of covers.
    uint32_t cover = 0;
};

/// From 0 to 1, and 0 for what is not a number.
float Part(float value) {
    return value > 0.0f ? std::min(value, 1.0f) : 0.0f;
}

GroundVector3 ColourOf(const C3Vector& colour) {
    return { Part(colour.x), Part(colour.y), Part(colour.z) };
}

bool Gives(const DayNight::LightCover& cover, uint64_t column) {
    return (cover.given & column) != 0;
}

/// The value of a column, or the neutral one where the rows leave it out.
float Number(const DayNight::LightCover& cover, uint64_t column, float value, float neutral) {
    return Gives(cover, column) && std::isfinite(value) ? value : neutral;
}

/// A density for one yard, 0 where the rows leave it out.
float Density(const DayNight::LightCover& cover, uint64_t column, float value) {
    return std::max(Number(cover, column, value, 0.0f), 0.0f) / YARDS_OF_A_DENSITY;
}

/**
 * Whether the columns of a cover draw a fog. Without a density they draw none, even where the rows give an end: the
 * state has a line for such rows. A density of the high places alone is a fog when there is a band to be over.
 */
bool HasFog(const DayNight::LightCover& cover) {
    const LightDataRow& row = cover.data;
    return Density(cover, Column::FOG_DENSITY, row.fogDensity) > 0.0f ||
        (Density(cover, Column::FOG_HEIGHT_DENSITY, row.fogHeightDensity) > 0.0f && Number(cover, Column::FOG_HEIGHT_SCALER, row.fogHeightScaler, 0.0f) > 0.0f);
}

/// The colour of a column, 0x00RRGGBB, or the one that stands for it where the rows leave it out.
GroundVector3 Colour(const DayNight::LightCover& cover, uint64_t column, uint32_t value, const GroundVector3& other) {
    if (!Gives(cover, column)) {
        return other;
    }

    return { static_cast<float>((value >> 16) & 0xFF) / 255.0f, static_cast<float>((value >> 8) & 0xFF) / 255.0f, static_cast<float>(value & 0xFF) / 255.0f };
}

/// Goes from one colour to another by a part from 0 to 1.
void Blend(GroundVector3& colour, const GroundVector3& other, float part) {
    colour.x += (other.x - colour.x) * part;
    colour.y += (other.y - colour.y) * part;
    colour.z += (other.z - colour.z) * part;
}

/**
 * The colours of a cover. A far colour the rows leave out is the near one, a low colour the ordinary one. Where only
 * the low near colour is given the low far one is the same: the near colour would come back with the distance.
 */
FogColours ColoursOf(const DayNight::LightCover& cover) {
    const LightDataRow& row = cover.data;
    FogColours colours;
    colours.near = Colour(cover, Column::SKY_FOG, row.skyFog, {});
    colours.far = Colour(cover, Column::END_FOG, row.endFog, colours.near);
    colours.lowNear = Colour(cover, Column::FOG_HEIGHT_COLOR, row.fogHeightColor, colours.near);
    colours.lowFar = Colour(cover, Column::END_FOG_HEIGHT_COLOR, row.endFogHeightColor, Gives(cover, Column::END_FOG) ? colours.far : colours.lowNear);

    // Most rows have no colour for the sun and still a strength of 1, which would draw a black spot. A cone that starts
    // at a cosine of 1 has no width, and the programs divide by 1 minus the cosine.
    if (Gives(cover, Column::SUN_FOG) && Number(cover, Column::SUN_FOG_ANGLE, row.sunFogAngle, 0.0f) < 1.0f) {
        colours.sun = Colour(cover, Column::SUN_FOG, row.sunFog, {});
        colours.sunStrength = std::max(Number(cover, Column::SUN_FOG_STRENGTH, row.sunFogStrength, 0.0f), 0.0f);
    }

    return colours;
}

/**
 * The fog of a cover: its columns in the units of the programs. What stays neutral although the rows have a column
 * that may be meant for it:
 *
 * - end: FogEnd is under 100 yards in rows whose density leaves most of a colour at that distance. Taken as the
 *   distance at which nothing is seen, it would close the view there.
 * - start (FogScaler), offset and colourStart (FogStartOffset), heightSlack (FogZScalar): no use of these columns is
 *   known for sure.
 * - the end fog: no column is known for its share, and without one the programs do not draw it.
 */
GroundFog FogOf(const DayNight::LightCover& cover, float share, const FogColours& colours) {
    const GroundFog neutral;
    const LightDataRow& row = cover.data;
    GroundFog fog;
    fog.weight = share;
    fog.density = Density(cover, Column::FOG_DENSITY, row.fogDensity);
    fog.height = Number(cover, Column::FOG_HEIGHT, row.fogHeight, neutral.height);
    fog.heightRange = std::max(Number(cover, Column::FOG_HEIGHT_SCALER, row.fogHeightScaler, neutral.heightRange), 0.0f);
    fog.heightDensity = Density(cover, Column::FOG_HEIGHT_DENSITY, row.fogHeightDensity);

    const float colourDistance = Number(cover, Column::END_FOG_DISTANCE, row.endFogDistance, 0.0f);
    fog.colourDistance = colourDistance > 0.0f ? colourDistance : neutral.colourDistance;

    const auto& curve = row.fogHeightCoefficients;

    if (Gives(cover, Column::FOG_HEIGHT_COEFFICIENTS) && std::all_of(std::begin(curve), std::end(curve), [](float number) { return std::isfinite(number); })) {
        std::copy(std::begin(curve), std::end(curve), fog.heightCurve.begin());
    }

    if (colours.sunStrength > 0.0) {
        fog.sunCone = Number(cover, Column::SUN_FOG_ANGLE, row.sunFogAngle, neutral.sunCone);
        fog.sunStrength = static_cast<float>(colours.sunStrength);
    }

    return fog;
}

/// The blended fog of the state: the line of the 3.3.5 programs, the same at all heights and of one colour.
GroundFog OlderFog(const DayNight::FogCurve& curve, float share) {
    GroundFog fog;
    fog.weight = share;
    fog.older = true;
    // The programs give it the colours of the first fog, which may have a far one: it keeps to the near one.
    fog.colourStart = GroundFog().end;

    const float start = curve.startFraction * curve.end;
    const bool draws = std::isfinite(curve.end) && std::isfinite(start) && std::isfinite(curve.rate);

    // Without an end it draws nothing.
    fog.start = draws ? start : 0.0f;
    fog.end = draws ? curve.end : 0.0f;
    fog.olderPower = draws ? curve.rate : 1.0f;
    return fog;
}

void SetColours(GroundFog& fog, const FogColours& colours) {
    fog.nearColour = colours.near;
    fog.farColour = colours.far;
    fog.lowNearColour = colours.lowNear;
    fog.lowFarColour = colours.lowFar;
    fog.sunColour = colours.sun;
}

/// What a cover weighs in the blend. 0 for one without rows.
float ShareOf(const DayNight::LightCover& cover) {
    return cover.hasData ? Part(cover.share) : 0.0f;
}

/// The colour in the blend of the lights that are not covers: the four colours without a sun.
FogColours OneColour(const GroundVector3& colour) {
    return { colour, colour, colour, colour, {}, 0.0 };
}

/// One number of the colour the lights that are not covers have, so that the blend with the covers is the one of the state.
float Rest(float blended, float covers, float sum, float lack) {
    return Part((blended - covers * sum) / lack);
}

} // namespace

GroundFogList MakeGroundFogs(const DayNight::LightState& state) {
    constexpr uint32_t COVERS = DayNight::LightState::COVERS;
    const FogColours stateColours = OneColour(ColourOf(state.fog.color));
    const uint32_t covers = state.newerMap && !state.liquidLight && !state.overrideLight ? std::min(state.coverCount, COVERS) : 0;
    std::array<FogPart, COVERS + 1> parts;
    uint32_t count = 0;
    // The shares of all covers, for the colours.
    float sum = 0.0f;
    // What the older fog weighs: the shares of the covers without a density, then what the shares lack.
    float olderShare = 0.0f;
    // The colours of the place. Each cover goes over those before it by its part of the sum so far, so that one alone
    // is taken as it is.
    FogColours place;

    for (uint32_t i = 0; i < covers; i++) {
        const float share = ShareOf(state.covers[i]);

        if (share <= 0.0f) {
            continue;
        }

        const FogColours colours = ColoursOf(state.covers[i]);
        sum += share;

        if (HasFog(state.covers[i])) {
            parts[count++] = { share, i };
        } else {
            olderShare += share;
        }

        const float part = share / sum;
        Blend(place.near, colours.near, part);
        Blend(place.far, colours.far, part);
        Blend(place.lowNear, colours.lowNear, part);
        Blend(place.lowFar, colours.lowFar, part);

        // A fog without a sun shows none of this colour, so it has no part in it; the others by how much they show.
        const double sun = share * colours.sunStrength;

        if (sun > 0.0) {
            place.sunStrength += sun;
            Blend(place.sun, colours.sun, static_cast<float>(sun / place.sunStrength));
        }
    }

    GroundFogList list;

    if (sum <= 0.0f) {
        list.fogs[0] = OlderFog(state.fog, 1.0f);
        SetColours(list.fogs[0], stateColours);
        list.count = 1;
        return list;
    }

    const float lack = 1.0f - sum;

    if (lack >= LEAST_LACK) {
        // The state only has the colour of all lights together: what the covers do not explain of it is that of the
        // others. The near colour becomes the one of the state, and the rest of the place takes the others in too.
        const GroundVector3& blended = stateColours.near;
        const GroundVector3 rest = { Rest(blended.x, place.near.x, sum, lack), Rest(blended.y, place.near.y, sum, lack), Rest(blended.z, place.near.z, sum, lack) };
        Blend(place.near, rest, lack);
        Blend(place.far, rest, lack);
        Blend(place.lowNear, rest, lack);
        Blend(place.lowFar, rest, lack);
        olderShare += lack;
    }

    if (olderShare > 0.0f) {
        // Alone it has the whole place, whatever the rounding of the shares.
        parts[count] = { count == 0 ? 1.0f : std::min(olderShare, 1.0f), covers };
        count++;
    }

    std::sort(parts.begin(), parts.begin() + count, [](const FogPart& a, const FogPart& b) { return a.share != b.share ? a.share > b.share : a.cover < b.cover; });
    list.count = std::min(count, GROUND_MIXED_FOGS);

    for (uint32_t i = 0; i < list.count; i++) {
        const FogPart& part = parts[i];
        const bool older = part.cover == covers;
        const FogColours colours = older ? stateColours : ColoursOf(state.covers[part.cover]);
        list.fogs[i] = older ? OlderFog(state.fog, part.share) : FogOf(state.covers[part.cover], part.share, colours);
        SetColours(list.fogs[i], i == 0 ? place : colours);
    }

    return list;
}
