#include "game/world/terrain/GroundFogs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "game/world/lighting/LightState.h"

// See GroundFogs.h.

namespace {

using ModernPrograms::GROUND_MIXED_FOGS;
using ModernPrograms::GroundFog;
using ModernPrograms::GroundVector3;

/// The rows give a density for this many yards, the programs take it for one.
constexpr float YARDS_OF_A_DENSITY = 1000.0f;
/// A share under this moves a colour by less than half of a step of 1/255: it is rounding, not a light.
constexpr float LEAST_LACK = 0.5f / 255.0f;
/// The distance of a far colour that never comes.
constexpr float NO_FAR_COLOUR = GroundFog().end;
/// The part of a colour column that is its colour, 0x00RRGGBB.
constexpr uint32_t COLOUR_PARTS = 0x00FFFFFF;

/// The four colours of a fog.
struct FogColours {
    GroundVector3 near;
    GroundVector3 far;
    GroundVector3 lowNear;
    GroundVector3 lowFar;
};

/// A colour of the sun in a fog, and how much it shows. In a blend the sum of what its parts show. 0: `colour` is none.
struct FogSun {
    GroundVector3 colour;
    double shows = 0.0;
};

/**
 * What a LightData row says of its fog, with a value for all it leaves out. A row without a band has the same fog at all
 * heights: its fog over the plane is the one under it, and any plane will do.
 *
 * The values that mean nothing for the fog of the row are chosen with care too: beside other covers it is drawn with
 * the colours of the whole place, which may have a far and a low colour where the row has none.
 */
struct RowFog {
    FogColours colours;
    /// For one yard.
    float density = 0.0f;
    float heightDensity = 0.0f;
    float height = 0.0f;
    /// 0 without a band: `height` then means nothing.
    float heightRange = 0.0f;
    std::array<float, 4> heightCurve = GroundFog().heightCurve;
    float colourDistance = NO_FAR_COLOUR;
    /// 0 without a sun; its colour and its cone then mean nothing.
    float sunStrength = 0.0f;
    GroundVector3 sunColour;
    float sunCone = 0.0f;

    bool Draws() const { return this->density > 0.0f || this->heightDensity > 0.0f; }
};

/// What a cover says of its fog at the time of day.
struct CoverFog {
    /// Of both rows.
    FogColours colours;
    /// The part of the cover its own fog has, from 0 to 1. The older fog has the rest.
    float part = 0.0f;
    /// Without a weight, and without the four colours above.
    GroundFog fog;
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

/// A number of a row that has to be over 0; 0 when it is not, or is no number.
float Positive(float value) {
    return value > 0.0f && std::isfinite(value) ? value : 0.0f;
}

bool GivesColour(uint32_t value) {
    return (value & COLOUR_PARTS) != 0;
}

/// The colour of a column, 0x00RRGGBB.
GroundVector3 Colour(uint32_t value) {
    return { static_cast<float>((value >> 16) & 0xFF) / 255.0f, static_cast<float>((value >> 8) & 0xFF) / 255.0f, static_cast<float>(value & 0xFF) / 255.0f };
}

/// Goes from one colour to another by a part from 0 to 1.
void Blend(GroundVector3& colour, const GroundVector3& other, float part) {
    colour.x += (other.x - colour.x) * part;
    colour.y += (other.y - colour.y) * part;
    colour.z += (other.z - colour.z) * part;
}

void Blend(FogColours& colours, const FogColours& others, float part) {
    Blend(colours.near, others.near, part);
    Blend(colours.far, others.far, part);
    Blend(colours.lowNear, others.lowNear, part);
    Blend(colours.lowFar, others.lowFar, part);
}

/// Suns are blended by how much they show: one that does not show has no part in the colour.
void Blend(FogSun& sun, const GroundVector3& other, double shows) {
    if (shows > 0.0) {
        sun.shows += shows;
        Blend(sun.colour, other, static_cast<float>(shows / sun.shows));
    }
}

/**
 * The colours of a row. A far colour it leaves out is its near one, a low colour the ordinary one. Where only the low
 * near colour is given the low far one is the same: the near colour would come back with the distance.
 */
FogColours ColoursOf(const LightDataRow& row, bool hasBand) {
    FogColours colours;
    colours.near = Colour(row.skyFog);
    colours.far = GivesColour(row.endFog) ? Colour(row.endFog) : colours.near;
    colours.lowNear = colours.near;
    colours.lowFar = colours.far;

    if (hasBand && GivesColour(row.fogHeightColor)) {
        colours.lowNear = Colour(row.fogHeightColor);
        colours.lowFar = GivesColour(row.endFog) ? colours.far : colours.lowNear;
    }

    if (hasBand && GivesColour(row.endFogHeightColor)) {
        colours.lowFar = Colour(row.endFogHeightColor);
    }

    return colours;
}

/**
 * The fog of a row, in the units of the programs. What stays neutral although the rows have a column that may be meant
 * for it:
 *
 * - end: FogEnd is under 100 yards in rows whose density leaves most of a colour at that distance. Taken as the
 *   distance at which nothing is seen, it would close the view there.
 * - start (FogScaler), offset and colourStart (FogStartOffset), heightSlack (FogZScalar): no use of these columns is
 *   known for sure.
 * - the end fog: no column is known for its share, and without one the programs do not draw it.
 */
RowFog FogOf(const LightDataRow& row) {
    RowFog fog;
    fog.density = Positive(row.fogDensity) / YARDS_OF_A_DENSITY;
    fog.heightDensity = fog.density;
    fog.heightRange = Positive(row.fogHeightScaler);
    const bool hasBand = fog.heightRange > 0.0f;

    if (hasBand) {
        const auto& curve = row.fogHeightCoefficients;
        const bool finite = std::all_of(std::begin(curve), std::end(curve), [](float number) { return std::isfinite(number); });
        const bool given = std::any_of(std::begin(curve), std::end(curve), [](float number) { return number != 0.0f; });
        fog.heightDensity = Positive(row.fogHeightDensity) / YARDS_OF_A_DENSITY;
        fog.height = std::isfinite(row.fogHeight) ? row.fogHeight : 0.0f;

        // The row has the constant first, the programs the third power.
        if (finite && given) {
            std::reverse_copy(std::begin(curve), std::end(curve), fog.heightCurve.begin());
        }
    }

    fog.colours = ColoursOf(row, hasBand);
    const float colourDistance = Positive(row.endFogDistance);

    if (colourDistance > 0.0f) {
        fog.colourDistance = std::min(colourDistance, NO_FAR_COLOUR);
    } else if (GivesColour(row.endFog) || (hasBand && GivesColour(row.endFogHeightColor))) {
        // A far colour without a distance is there from the first yard on.
        fog.colourDistance = GroundFog().colourDistance;
    }

    // Most rows have no colour for the sun and still a strength of 1, which would draw a black spot. A cone that starts
    // at a cosine of 1 has no width, and the programs divide by 1 minus the cosine.
    const float cone = std::isfinite(row.sunFogAngle) ? row.sunFogAngle : 0.0f;

    if (GivesColour(row.sunFog) && cone < 1.0f) {
        fog.sunStrength = Positive(row.sunFogStrength);
        fog.sunColour = Colour(row.sunFog);
        fog.sunCone = cone;
    }

    return fog;
}

/// Between two values by a part from 0 to 1; the other value where one means nothing.
float Mix(float from, bool fromCounts, float to, bool toCounts, float t) {
    if (fromCounts != toCounts) {
        return fromCounts ? from : to;
    }

    return std::lerp(from, to, t);
}

/// Between a distance and none the way to the far colour gets longer without a limit, as the far colour itself fades.
float MixDistance(float from, float to, float t) {
    const bool fromHas = from < NO_FAR_COLOUR, toHas = to < NO_FAR_COLOUR;

    if (fromHas == toHas) {
        return std::lerp(from, to, t);
    }

    const float part = fromHas ? 1.0f - t : t;
    return part > 0.0f ? std::min((fromHas ? from : to) / part, NO_FAR_COLOUR) : NO_FAR_COLOUR;
}

/**
 * The fog of a cover between its two rows. Each row has its values before they are mixed, so nothing a row leaves out
 * is mixed as a 0. Where one row draws no fog the fog is that of the other, as it is, over a part of the cover that goes
 * to 0 with the time. A row alone stands for both; without any the cover has no rows.
 */
CoverFog FogOf(const DayNight::LightCover& cover) {
    const LightDataRow& first = cover.before ? *cover.before : *cover.after;
    const LightDataRow& second = cover.after ? *cover.after : first;
    const float t = Part(cover.t);
    const RowFog from = FogOf(first);
    const RowFog to = &second == &first ? from : FogOf(second);

    CoverFog mixed;
    mixed.colours = from.colours;
    Blend(mixed.colours, to.colours, t);

    // Where the numbers of the fog are between the two rows.
    float at = t;
    mixed.part = 1.0f;

    if (from.Draws() != to.Draws()) {
        at = from.Draws() ? 0.0f : 1.0f;
        mixed.part = from.Draws() ? 1.0f - t : t;
    } else if (!from.Draws()) {
        mixed.part = 0.0f;
    }

    GroundFog& fog = mixed.fog;
    fog.density = std::lerp(from.density, to.density, at);
    fog.heightDensity = std::lerp(from.heightDensity, to.heightDensity, at);
    fog.height = Mix(from.height, from.heightRange > 0.0f, to.height, to.heightRange > 0.0f, at);
    fog.heightRange = std::lerp(from.heightRange, to.heightRange, at);
    fog.colourDistance = MixDistance(from.colourDistance, to.colourDistance, at);

    for (size_t i = 0; i < fog.heightCurve.size(); i++) {
        fog.heightCurve[i] = std::lerp(from.heightCurve[i], to.heightCurve[i], at);
    }

    FogSun sun;
    Blend(sun, from.sunColour, (1.0 - at) * from.sunStrength);
    Blend(sun, to.sunColour, static_cast<double>(at) * to.sunStrength);
    fog.sunColour = sun.colour;
    fog.sunStrength = std::lerp(from.sunStrength, to.sunStrength, at);
    fog.sunCone = Mix(from.sunCone, from.sunStrength > 0.0f, to.sunCone, to.sunStrength > 0.0f, at);
    return mixed;
}

/// The blended fog of the state: the line of the 3.3.5 programs, the same at all heights and of one colour.
GroundFog OlderFog(const DayNight::FogCurve& curve, float farClip) {
    GroundFog fog;
    fog.older = true;
    // The programs give it the colours of the first fog, which may have a far one: it keeps to the near one.
    fog.colourStart = NO_FAR_COLOUR;

    const float end = Positive(farClip) > 0.0f ? std::min(curve.end, farClip) : curve.end;
    const float start = curve.startFraction * end;
    const bool draws = std::isfinite(end) && std::isfinite(start) && std::isfinite(curve.rate);

    // Without an end it draws nothing.
    fog.start = draws ? start : 0.0f;
    fog.end = draws ? end : 0.0f;
    fog.olderPower = draws ? curve.rate : 1.0f;
    return fog;
}

void SetColours(GroundFog& fog, const FogColours& colours) {
    fog.nearColour = colours.near;
    fog.farColour = colours.far;
    fog.lowNearColour = colours.lowNear;
    fog.lowFarColour = colours.lowFar;
}

/// What a cover weighs in the blend. 0 for one without rows.
float ShareOf(const DayNight::LightCover& cover) {
    return cover.hasData && (cover.before || cover.after) ? Part(cover.share) : 0.0f;
}

/// One number of the colour the lights that are not covers have, so that the blend with the covers is the one of the state.
float Rest(float blended, float covers, float sum, float lack) {
    return Part((blended - covers * sum) / lack);
}

} // namespace

GroundFogList MakeGroundFogs(const DayNight::LightState& state, float farClip) {
    constexpr uint32_t COVERS = DayNight::LightState::COVERS;
    const GroundVector3 blended = ColourOf(state.fog.color);
    const FogColours stateColours = { blended, blended, blended, blended };
    const uint32_t covers = state.newerMap && !state.liquidLight && !state.overrideLight ? std::min(state.coverCount, COVERS) : 0;
    std::array<CoverFog, COVERS> own;
    std::array<FogPart, COVERS + 1> parts;
    uint32_t count = 0;
    // The shares of all covers, for the colours.
    float sum = 0.0f;
    // What the older fog weighs: what the covers leave to it, then what the shares lack.
    float olderShare = 0.0f;
    // The colours of the place. Each cover goes over those before it by its part of the sum so far, so that one alone
    // is taken as it is.
    FogColours place;
    FogSun sun;

    for (uint32_t i = 0; i < covers; i++) {
        const float share = ShareOf(state.covers[i]);

        if (share <= 0.0f) {
            continue;
        }

        own[i] = FogOf(state.covers[i]);
        own[i].fog.weight = share * own[i].part;
        sum += share;
        olderShare += share * (1.0f - own[i].part);

        if (own[i].fog.weight > 0.0f) {
            parts[count++] = { own[i].fog.weight, i };
        }

        Blend(place, own[i].colours, share / sum);
        Blend(sun, own[i].fog.sunColour, static_cast<double>(own[i].fog.weight) * own[i].fog.sunStrength);
    }

    GroundFogList list;

    if (sum <= 0.0f) {
        list.fogs[0] = OlderFog(state.fog, farClip);
        list.fogs[0].weight = 1.0f;
        SetColours(list.fogs[0], stateColours);
        list.count = 1;
        return list;
    }

    const float lack = 1.0f - sum;

    if (lack >= LEAST_LACK) {
        // The state only has the colour of all lights together: what the covers do not explain of it is that of the
        // others. The near colour becomes the one of the state, and the rest of the place takes the others in too.
        const GroundVector3 rest = { Rest(blended.x, place.near.x, sum, lack), Rest(blended.y, place.near.y, sum, lack), Rest(blended.z, place.near.z, sum, lack) };
        Blend(place, { rest, rest, rest, rest }, lack);
        olderShare += lack;
    }

    if (olderShare > 0.0f || count == 0) {
        // Alone it has the whole place, whatever the rounding of the shares.
        parts[count] = { count == 0 ? 1.0f : std::min(olderShare, 1.0f), covers };
        count++;
    }

    std::sort(parts.begin(), parts.begin() + count, [](const FogPart& a, const FogPart& b) { return a.share != b.share ? a.share > b.share : a.cover < b.cover; });
    list.count = std::min(count, GROUND_MIXED_FOGS);

    for (uint32_t i = 0; i < list.count; i++) {
        const FogPart& part = parts[i];
        const bool older = part.cover == covers;
        list.fogs[i] = older ? OlderFog(state.fog, farClip) : own[part.cover].fog;
        list.fogs[i].weight = part.share;
        SetColours(list.fogs[i], older ? stateColours : own[part.cover].colours);
    }

    SetColours(list.fogs[0], place);
    list.fogs[0].sunColour = sun.colour;
    return list;
}

GroundFogList MixGroundFogs(const GroundFogList& place, const GroundFog& other, float share) {
    const float part = Part(share);

    if (part <= 0.0f) {
        return place;
    }

    GroundFogList list;
    GroundFog room = other;
    room.weight = part;

    if (part >= 1.0f) {
        list.fogs[0] = room;
        list.count = 1;
        return list;
    }

    // It keeps to the near colour of the first fog, which may have a far one.
    room.colourStart = NO_FAR_COLOUR;
    bool isIn = false;

    for (const GroundFog& given : place.View()) {
        GroundFog fog = given;
        fog.weight *= 1.0f - part;

        if (!isIn && room.weight > fog.weight && list.count < list.fogs.size()) {
            list.fogs[list.count++] = room;
            isIn = true;
        }

        if (list.count < list.fogs.size()) {
            list.fogs[list.count++] = fog;
        }
    }

    if (!isIn && list.count < list.fogs.size()) {
        list.fogs[list.count++] = room;
    }

    const GroundFog& first = place.fogs[0];
    FogColours colours = { first.nearColour, first.farColour, first.lowNearColour, first.lowFarColour };
    Blend(colours, { other.nearColour, other.farColour, other.lowNearColour, other.lowFarColour }, part);
    SetColours(list.fogs[0], colours);
    list.fogs[0].sunColour = first.sunColour;
    return list;
}
