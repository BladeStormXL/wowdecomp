#pragma once

#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/data/tables/LightRows.h"

namespace DayNight {

/** The fog as the bands or the rows of a light give it, before it takes the shape the programs of this client draw. */
struct GivenFog {
    /// Where the fog ends, in yards: the band of the 3.3.5 tables, or FogEnd, else MainFogEndDist, of LightData. Beside
    /// a density it is an outer cut, not the end of the fog. In a blend it is the mean of the ends the lights give, each
    /// by its part of the blend: a light that gives none does not draw it nearer. 0 when no light left in the blend
    /// gives one.
    float end = 0.0f;
    /// Where the fog starts, as a part of `end`: from -1 to 1 in the bands, FogScaler in LightData. In a blend the mean
    /// over the lights that give an end, as `end` is. 0 without an end.
    float startFraction = 0.0f;
    /// FogDensity of LightData: e^(-density / 1000 * d) is left of a colour at d yards. 0 for none, always so in the
    /// 3.3.5 tables. In a blend it is the sum of the densities, each by the part of its light, and a light without one
    /// adds nothing: it is the density to draw, with no part to apply.
    float density = 0.0f;
    /// The part of the blend, from 0 to 1, whose lights give an end: how much of the fog `end` and `startFraction` are
    /// to be applied to. 1 for one light that gives an end and for any blend of 3.3.5 lights, 0 when none gives one.
    float endPart = 0.0f;

    /// Goes towards another fog by a part from 0 to 1: at 1 nothing is left of this one.
    void BlendTowards(const GivenFog& other, float t);
};

/**
 * The fog of a light: the colour far things take, and how much of it. At a depth d along the view, in yards, what is
 * left of a colour is
 *
 *     clamp((end - d) / (end - start), 0, 1) ^ rate, with start = startFraction * end
 *
 * which is what the programs of the ground, the models, the buildings and the water draw. They take the far clip for
 * `end` when it is nearer, and the start is then a part of that. The fog of a building, the one a script sets and the
 * thicker one under a liquid are put over this one later and are not here. The three numbers have one of two shapes:
 *
 * - On a map under 530 (fog mode 0): a straight line. `end` is the end the light gives, 10 yards at least, `rate` is 1.
 * - On a map from 530 up (fog mode 1): a curve that ends at the far clip, so `end` is the far clip of the camera, and
 *   the fog of the light is in `rate`. A light that gives an end has 1.5 for a far end to 7 for a near one. A light
 *   nearer than 27.8 yards keeps the straight line and its own end.
 *
 * A LightData row with a density starts at 0. In mode 1 its rate is density / 1000 * end: near the eye the curve is
 * e^(-density / 1000 * d), then it falls faster, to 0 at the far clip. In mode 0 its line ends at 2000 / density.
 *
 * On a map without a light the end is past any far clip, the start 0.5 and the rate 4: a fog over the farther half of
 * what the camera sees, with nothing in `given`. The height, the end colour and the coefficients of a
 * LightData row are not here: nothing draws from them yet, and the covers have them.
 */
struct FogCurve {
    C3Vector color;
    /// In yards. In mode 1 the far clip: the end the light gives is in `given`.
    float end = 0.0f;
    /// The fog starts at this part of `end`: from -1 to 1 in mode 0, where the bands may start it behind the eye, from
    /// 0 to 1 in mode 1.
    float startFraction = 0.0f;
    /// The power of the curve: 1 is a straight line, more hides near things sooner.
    float rate = 0.0f;
    /// The same fog as the rows give it, blended over the lights of the place as the colours are.
    GivenFog given;
};

/**
 * The columns of LightData a LightCover tells apart, one bit each: the bits of LightCover::given.
 *
 * In the columns of ZERO_IS_NOT_GIVEN a 0 is not a colour or a distance: the row leaves the column out, because the
 * sky is a model, the fog has another shape, or the value is the one of another column.
 *
 * The columns of ZERO_IS_NO_SHAPE are numbers that make the shape of a fog together. FogHeightScaler goes with
 * FogHeight: when the scaler is 0 the row has no shape by height, and its height, which may well be 0 beside a scaler,
 * says nothing. Of MainFogCoefficients and HeightDensityFogCoefficients the four numbers go together: when all four
 * are 0 the row has no such curve, while a single 0 is a number of the curve. This is deduced from the numbers, which
 * look like the cubics of a fog that ends: it is not proved.
 *
 * FogHeightCoefficients is in neither. Four zeros there stand for 0, 1, 0, 0: a straight line over the band the scaler
 * gives. This is deduced as well, and not proved: nearly all the rows with four zeros beside a row with a curve have a
 * scaler and a density by height, so they have that fog, and four zeros taken as they are would make it nothing.
 * Its constant is the first of the four: read so, nine curves in ten go from 0 to 1 and only rise, and the plainest is a
 * straight line. This is deduced from the numbers too. The two other curves are supposed to have the same order.
 *
 * In the other columns 0 is a value like any other.
 */
namespace LightColumn {

constexpr uint64_t DIRECT = 1ull << 0;
constexpr uint64_t AMBIENT = 1ull << 1;
constexpr uint64_t SKY_TOP = 1ull << 2;
constexpr uint64_t SKY_MIDDLE = 1ull << 3;
constexpr uint64_t SKY_BAND_1 = 1ull << 4;
constexpr uint64_t SKY_BAND_2 = 1ull << 5;
constexpr uint64_t SKY_SMOG = 1ull << 6;
constexpr uint64_t SKY_FOG = 1ull << 7;
constexpr uint64_t SUN = 1ull << 8;
constexpr uint64_t CLOUD_SUN = 1ull << 9;
constexpr uint64_t CLOUD_EMISSIVE = 1ull << 10;
constexpr uint64_t CLOUD_LAYER_1_AMBIENT = 1ull << 11;
constexpr uint64_t CLOUD_LAYER_2_AMBIENT = 1ull << 12;
constexpr uint64_t OCEAN_CLOSE = 1ull << 13;
constexpr uint64_t OCEAN_FAR = 1ull << 14;
constexpr uint64_t RIVER_CLOSE = 1ull << 15;
constexpr uint64_t RIVER_FAR = 1ull << 16;
constexpr uint64_t SHADOW_OPACITY = 1ull << 17;
constexpr uint64_t HORIZON_AMBIENT = 1ull << 18;
constexpr uint64_t GROUND_AMBIENT = 1ull << 19;
constexpr uint64_t END_FOG = 1ull << 20;
constexpr uint64_t SUN_FOG = 1ull << 21;
constexpr uint64_t FOG_HEIGHT_COLOR = 1ull << 22;
constexpr uint64_t END_FOG_HEIGHT_COLOR = 1ull << 23;
constexpr uint64_t FOG_END = 1ull << 24;
constexpr uint64_t FOG_SCALER = 1ull << 25;
constexpr uint64_t FOG_DENSITY = 1ull << 26;
constexpr uint64_t FOG_HEIGHT = 1ull << 27;
constexpr uint64_t FOG_HEIGHT_SCALER = 1ull << 28;
constexpr uint64_t FOG_HEIGHT_DENSITY = 1ull << 29;
constexpr uint64_t FOG_Z_SCALAR = 1ull << 30;
constexpr uint64_t MAIN_FOG_START_DIST = 1ull << 31;
constexpr uint64_t MAIN_FOG_END_DIST = 1ull << 32;
constexpr uint64_t SUN_FOG_ANGLE = 1ull << 33;
constexpr uint64_t CLOUD_DENSITY = 1ull << 34;
constexpr uint64_t END_FOG_DISTANCE = 1ull << 35;
constexpr uint64_t FOG_START_OFFSET = 1ull << 36;
constexpr uint64_t SUN_FOG_STRENGTH = 1ull << 37;
constexpr uint64_t FOG_HEIGHT_COEFFICIENTS = 1ull << 38;
constexpr uint64_t MAIN_FOG_COEFFICIENTS = 1ull << 39;
constexpr uint64_t HEIGHT_DENSITY_FOG_COEFFICIENTS = 1ull << 40;
constexpr uint64_t COLOR_GRADING_FILE = 1ull << 41;
constexpr uint64_t DARKER_COLOR_GRADING_FILE = 1ull << 42;

constexpr uint64_t ZERO_IS_NOT_GIVEN = SKY_TOP | SKY_MIDDLE | SKY_BAND_1 | SKY_BAND_2 | SKY_SMOG | SUN | CLOUD_SUN | OCEAN_CLOSE | OCEAN_FAR | RIVER_CLOSE | RIVER_FAR | SHADOW_OPACITY | HORIZON_AMBIENT |
    GROUND_AMBIENT | END_FOG | SUN_FOG | FOG_HEIGHT_COLOR | END_FOG_HEIGHT_COLOR | FOG_END | FOG_SCALER | FOG_DENSITY | MAIN_FOG_END_DIST | END_FOG_DISTANCE | COLOR_GRADING_FILE |
    DARKER_COLOR_GRADING_FILE;
constexpr uint64_t ZERO_IS_NO_SHAPE = FOG_HEIGHT_SCALER | MAIN_FOG_COEFFICIENTS | HEIGHT_DENSITY_FOG_COEFFICIENTS;

} // namespace LightColumn

/**
 * The bits of LightParams.flags that are named here. A set of the 3.3.5 file has no such column: its flags are 0.
 */
namespace LightParamsFlag {

/// The sun, the moons and the stars this client draws by itself are not drawn under a set with the bit.
constexpr uint32_t HIDE_SUN = 0x4;
constexpr uint32_t HIDE_MOON = 0x8;
constexpr uint32_t HIDE_STARS = 0x10;
/// Nothing here follows these two yet: the set has a celestial sphere of its own, and its fog by height is above a
/// plane.
constexpr uint32_t OVERRIDE_CELESTIAL_SPHERE = 0x20;
constexpr uint32_t HEIGHT_FOG_ABOVE_PLANE = 0x40;

} // namespace LightParamsFlag

/**
 * One light of the newer tables that covers the place: its rows, how much of the place it covers, and what its
 * LightData rows give at the time of day, column by column and as the files have them. Nothing here is blended with
 * another light, and nothing is given a value the rows do not have: a column that is 0 in the rows is 0 here, and
 * `given` tells a column the rows leave out from one they give.
 */
struct LightCover {
    const LightRow* light = nullptr;
    /// The set of the light for clear weather, above or under water as the camera is. Never null.
    const LightParamsRow* params = nullptr;
    /// The skybox of the set; null for none.
    const LightSkyboxRow* skybox = nullptr;
    /// How much of the place the sphere of the light covers by itself: 1 inside it, down to 0 at its outer edge; 1 for
    /// the light of the whole map. What the light weighs in the colours of the state is `share`.
    float weight = 0.0f;
    /// What is left of the light in the colours of the state, from 0 to 1, once the lights blended after it are over
    /// it: for a sphere its weight times (1 - weight) of each light blended after it, for the light of the whole map
    /// LightState::baseWeight. 0 for a light that is wholly hidden, and for every cover under a liquid that has a light
    /// of its own. With a set that takes the place of the light (LightState::overrideLight) it is what the light would
    /// weigh without that set, as all of the cover is. See LightState::covers for what the shares add up to.
    float share = 0.0f;
    /// False when the set is a row of the 3.3.5 file: its light is in the bands of the 3.3.5 tables, not here. `data` is
    /// then all 0, `given` is 0, and there are no rows. A set of the newer file without a LightData row is never a cover.
    bool hasData = false;
    /// The two LightData rows around the time of day, and how far the time is from the first to the second, from 0 to 1:
    /// for a reader that mixes them its own way, or that fills what a row leaves out before it mixes. A reader may count
    /// on this: with `hasData` neither row is ever null and `t` is never under 0 nor over 1, whatever times the rows of
    /// the file have. They are the same row, and `t` is 0, when the set has one only. Null and 0 without data.
    const LightDataRow* before = nullptr;
    const LightDataRow* after = nullptr;
    float t = 0.0f;
    /// The columns the rows give: a bit of LightColumn is set when the column is not 0 in the row before the time of
    /// day or in the row after it, for a list of coefficients when one of its four numbers is not. For a column of
    /// LightColumn::ZERO_IS_NOT_GIVEN a bit that is not set says the rows leave the column out, for one of
    /// LightColumn::ZERO_IS_NO_SHAPE that neither row has the shape, and for LightColumn::FOG_HEIGHT_COEFFICIENTS that
    /// both rows have the straight line: see `data`. For another column it only says the value is 0.
    uint64_t given = 0;
    /// The columns at the time of day, between the row before and the row after. `id` is the row before, `time` the
    /// time asked. A colour is mixed part by part and stays 0x00RRGGBB, and a number is mixed, with a 0 too:
    /// `fogHeightDensity` fades to nothing towards a row that has none. The columns nothing names yet are those of the
    /// nearer row, and so is a file, unless the nearer row has none and the other one does.
    ///
    /// What only one of the two rows gives is not mixed with the 0 of the other: it is the value of the row that gives
    /// it, for the whole of the time between the two.
    /// - A column of LightColumn::ZERO_IS_NOT_GIVEN, by itself.
    /// - `fogHeightScaler` and `fogHeight` together, by the scaler alone: the height of the row without a scaler is not
    ///   used, whatever it is. When both rows or neither have a scaler, both columns are mixed.
    /// - `mainFogCoefficients` and `heightDensityFogCoefficients`, each as a whole, when all four are 0 in one row only.
    ///   Else each of the four is mixed.
    ///
    /// Such a column may then change at once when the time passes the row that leaves it out: it goes from what the row
    /// before that one gives to what the row after it gives, or to 0. A reader that wants it smooth has `before`,
    /// `after` and `t`. The colours of the state do not change at once.
    ///
    /// `fogHeightCoefficients` is always mixed. When all four are 0 in one row only, that row counts as 0, 1, 0, 0, the
    /// straight line: a curve is the sum of its coefficients, so the four mixed are the mix of the two curves. When all
    /// four are 0 in both rows they are 0 here and the bit of `given` is not set: the reader is to take 0, 1, 0, 0
    /// itself, by the bit and not by the zeros, and the curve then never changes at once from one row to the next.
    ///
    /// `shadowOpacity` is 0 in many rows of the newer file, and such a row still has cast shadows at full strength
    /// in the client the file is made for: what the column means there is not known, and 0 is not "no shadow".
    LightDataRow data;
};

/**
 * The light at the place and the time of the camera, in numbers from 0 to 1: what the day and night code made of the
 * lights around, once it has chosen and blended them. It is the same whether the rows behind it are the bands of the
 * 3.3.5 tables or the stamps of LightData; the horizon and ground ambients of a light of the 3.3.5 tables are its
 * ambient.
 *
 * It is the light of the place, before what the camera adds to it: the darkening under water, the flash of a
 * lightning, the fog of the room the camera is in. Those stay in DNInfo.
 *
 * Written once a frame at the end of DayNight::UpdateLighting, on the thread that updates the world, once the colours
 * and the direction of the frame are both worked out; read on that thread, after it. The rows it points to are rows
 * of the tables: they stay where they are for the session.
 *
 * Before the first frame every number is 0, the direction too, and there are no rows. After the world is left it is
 * the light of its last frame.
 */
struct LightState {
    C3Vector direct;
    C3Vector ambient;
    C3Vector horizonAmbient;
    C3Vector groundAmbient;
    /// From the top of the sky down: top, middle, the two bands above the horizon, the smog, the fog.
    C3Vector sky[6];
    C3Vector sun;
    /// The side of a cloud the sun lights, its glow, and the ambient of the two layers.
    C3Vector clouds[4];
    C3Vector riverShallow;
    C3Vector riverDeep;
    C3Vector oceanShallow;
    C3Vector oceanDeep;
    /// River shallow and deep, ocean shallow and deep, from 0 for clear to 1.
    float waterAlpha[4] = {};
    FogCurve fog;
    /// How dark a shadow is, from 0 to 1, as the 3.3.5 bands give it. A set of the newer table whose rows have 0 in
    /// the column gets the opacity most sets of the 3.3.5 bands have: 0 there never says "no shadow", and what the
    /// column means in the newer file is not known. The raw value is in the covers.
    float shadowOpacity = 0.0f;
    /// How strong the glow of the whole picture is, as LightParams gives it: 0 for none, 0.5 on a map without a light.
    float glow = 0.0f;

    /// The rows with the most weight in the blend: the Light row, its set, and the skybox. A LightParams or a
    /// LightSkybox id can be a row of the 3.3.5 file and another row of the newer one: the pointer is the row that
    /// was used, and the table tells its file (KindOf). Null for none. `light` is null under a liquid that has a
    /// light of its own, and `params` is then the set of the liquid. With a set that takes the place of the light
    /// (`overrideLight`), `params` is that set, `skyboxRow` its skybox when it has one, and `light` that of the place.
    const LightRow* light = nullptr;
    const LightParamsRow* params = nullptr;
    const LightSkyboxRow* skyboxRow = nullptr;
    /// The ids of the three rows above, 0 for none. An id alone does not say which file its row is of.
    uint32_t lightId = 0;
    uint32_t paramsId = 0;
    uint32_t skybox = 0;
    /// LightParams.flags of `params`, all its bits as the file has them, 0 without a set: see LightParamsFlag. The sun,
    /// the moons and the stars are hidden by the bits of this set alone, the one with the greatest share of the blend:
    /// where lights mix they go at once when the place is more of the one than of any other.
    uint32_t paramsFlags = 0;
    /// What `params` says of the sun and of the celestial sphere, as the file has it, all 0 without a set and for a
    /// set of the 3.3.5 file, which has no such columns. Nothing here follows them yet: the sun of this client goes
    /// by the time of day alone, the same on every map, and `sunDirection` below is that one. The angles are the
    /// numbers of SunPolar and SunAzimuth, the two distances those of SunAttenuationStart and SunAttenuationEnd.
    C3Vector overrideCelestialSphere;
    C3Vector overrideSunPosition;
    float sunPolar = 0.0f;
    float sunAzimuth = 0.0f;
    float sunAttenuationStart = 0.0f;
    float sunAttenuationEnd = 0.0f;
    /// LightSkybox.flags of `skyboxRow`, all its bits as the file has them, 0 without a skybox. The day and night code
    /// follows 0x1 and 0x2 where it draws the skybox. Nothing follows the others yet.
    uint32_t skyboxFlags = 0;

    /// The way the light of the sun travels, of length 1, in the axes of the world, from the time of day of this
    /// frame: DayNight::SunDirection, brought to length 1.
    C3Vector sunDirection;

    /// Whether a light of the map, a sphere or the light of the whole map, has a set of clear weather with LightData
    /// rows: only then are there covers. It says nothing of the place: on such a map a place may be lit by lights of
    /// the 3.3.5 bands alone, by lights with LightData rows alone, or by both. The shares of the covers that have
    /// data tell which: their sum is 0 where the fog is the older one alone, 1 where no older light is left, and
    /// between the two the older fog has what the sum lacks to 1.
    bool newerMap = false;
    /// Whether the camera is in a liquid that has a light of its own: the colours above are then that light alone,
    /// while the base and the covers below still tell the lights of the place.
    bool liquidLight = false;
    /// Whether a set takes the place of the light, for a ghost or an effect on the screen. The colours and the fog are
    /// then those of that set, for clear weather. The glow and the water alphas stay those of the place, and so do
    /// `light`, the base and the covers below: they tell the light the set hides.
    bool overrideLight = false;

    /// The light everything else is blended over: the light of the whole map, else, on a map that has none, light 1
    /// of the 3.3.5 table. It may be a row of either file, on a map of either kind. `baseParams` is its set for clear
    /// weather, null when it has none with colours. `baseWeight` is what is left of it in the colours above once the
    /// lights of the place are blended over it: 1 where nothing covers the place, 0 inside a sphere, and 0 under a
    /// liquid that has a light of its own.
    ///
    /// `baseLight` is null when no map is loaded. When `baseParams` is null the lights are blended over what a map
    /// without a light has: white, an ambient of 0x404040, a fog that starts halfway to the far clip.
    const LightRow* baseLight = nullptr;
    const LightParamsRow* baseParams = nullptr;
    float baseWeight = 0.0f;

    static constexpr uint32_t COVERS = 12;
    /// On a map with `newerMap`: the spheres that cover the place, the one that covers it most first, then the light
    /// of the whole map when the map has one of its own (the base light above, with the weight 1). A cover may be a
    /// light of the 3.3.5 bands: `hasData` is then false, and its share is its own all the same. None on a map
    /// without `newerMap`, and none where no sphere reaches on a map that has no light of the whole map, whose base
    /// light is then light 1 of the table.
    ///
    /// The colours above are the blend of the day and night code: it starts from the base light and blends each
    /// sphere over the result so far, by the weight of the sphere. So the weights do not add up to 1, several can be
    /// 1, and what is left of the base light is `baseWeight`. The covers are what the blend was made of, for a reader
    /// that mixes them its own way.
    ///
    /// The order here is not the order of the blend, which takes the sphere with the farthest middle first, and of two
    /// whose middles nearly touch the one with the larger inner part: what a light weighs cannot be worked out from
    /// the weights. `share` gives it, taken from the blend itself. The shares of all covers add up to 1 when the light
    /// of the whole map is one of them, else to 1 - `baseWeight`, but for the rounding. They add up to less when a
    /// light that is not a cover is in the blend, and what is missing is the part of such lights: the zone lights,
    /// the lights a script puts over another, and the spheres past the eleventh, for which there is no room. Under a
    /// liquid that has a light of its own they are all 0. A storm takes nothing from them: a light then has its share
    /// for its set of clear weather and its set of the storm together, mixed by the strength of the storm.
    ///
    /// Not in the covers, though in the colours: the set of a storm (a cover is the set of clear weather, above or
    /// under water), the zone lights a map gives with its ground, the lights a script puts over another for a time,
    /// the light of a liquid that has its own, and the set that takes the place of the light (`overrideLight`). A light
    /// whose set of clear weather is not in the tables is in neither.
    LightCover covers[COVERS];
    uint32_t coverCount = 0;
};

/** What this client draws in the sky by itself. */
struct SkyParts {
    bool stars = true;
    bool sun = true;
    bool moons = true;
};

/**
 * What the set with the most weight in the light of the frame lets the sky show: all three without a set, and under a
 * set of the 3.3.5 file. The sky and the glares are drawn by this.
 */
SkyParts ShownInSky();

/** The light of the last frame the world updated. */
const LightState& State();

} // namespace DayNight
