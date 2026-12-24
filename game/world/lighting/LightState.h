#pragma once

#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/data/tables/LightRows.h"

namespace DayNight {

/**
 * The fog of a light: the colour far things take, where it ends, and where it starts as a part of that distance.
 * The other numbers a LightData row has for its fog (density, height, the end colour, the coefficients) are not here
 * yet: nothing draws from them.
 */
struct FogCurve {
    C3Vector color;
    /// In yards.
    float end = 0.0f;
    /// The fog starts at this part of `end`, from 0 to 1.
    float startFraction = 0.0f;
    float rate = 0.0f;
};

/**
 * The columns of LightData a LightCover tells apart, one bit each: the bits of LightCover::given.
 *
 * In the columns of ZERO_IS_NOT_GIVEN a 0 is not a colour or a distance: the row leaves the column out, because the
 * sky is a model, the fog has another shape, or the value is the one of another column. In the other columns 0 is a
 * value like any other.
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
    GROUND_AMBIENT | END_FOG | SUN_FOG | FOG_HEIGHT_COLOR | END_FOG_HEIGHT_COLOR | FOG_END | FOG_SCALER | FOG_DENSITY | MAIN_FOG_END_DIST | COLOR_GRADING_FILE | DARKER_COLOR_GRADING_FILE;

} // namespace LightColumn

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
    /// the light of the whole map. It is not a share of the blend: see LightState::covers.
    float weight = 0.0f;
    /// False when the set has no LightData row: `data` is then all 0 and `given` is 0.
    bool hasData = false;
    /// The columns the rows give: a bit of LightColumn is set when the column is not 0 in the row before the time of
    /// day or in the row after it. For a column of LightColumn::ZERO_IS_NOT_GIVEN a bit that is not set says the
    /// rows leave the column out; for another column it only says the value is 0.
    uint64_t given = 0;
    /// The columns at the time of day, between the row before and the row after: a colour is mixed part by part
    /// and stays 0x00RRGGBB, a number is mixed, a file and the columns nothing names yet are those of the nearer row.
    /// A column of LightColumn::ZERO_IS_NOT_GIVEN that one of the two rows leaves out is the value of the other row:
    /// a 0 that says "not given" is never mixed with a value, but the column may then change at once when the time
    /// passes a row. The colours of the state do not. `id` is the row before, `time` the time asked.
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
    /// River shallow and deep, ocean shallow and deep.
    float waterAlpha[4] = {};
    FogCurve fog;
    /// How dark a shadow is, from 0 to 1, as the 3.3.5 bands give it. A set of the newer table whose rows have 0 in
    /// the column gets the opacity most sets of the 3.3.5 bands have: 0 there never says "no shadow", and what the
    /// column means in the newer file is not known. The raw value is in the covers.
    float shadowOpacity = 0.0f;
    float glow = 0.0f;

    /// The rows with the most weight in the blend: the Light row, its set, and the skybox. A LightParams or a
    /// LightSkybox id can be a row of the 3.3.5 file and another row of the newer one: the pointer is the row that
    /// was used, and the table tells its file (KindOf). Null for none. `light` is null under a liquid that has a
    /// light of its own, and `params` is then the set of the liquid.
    const LightRow* light = nullptr;
    const LightParamsRow* params = nullptr;
    const LightSkyboxRow* skyboxRow = nullptr;
    /// The ids of the three rows above, 0 for none. An id alone does not say which file its row is of.
    uint32_t lightId = 0;
    uint32_t paramsId = 0;
    uint32_t skybox = 0;

    /// The way the light of the sun travels, of length 1, in the axes of the world, from the time of day of this
    /// frame: DayNight::SunDirection, brought to length 1.
    C3Vector sunDirection;

    /// Whether the lights of the map are rows of the newer Light table. Only then are there covers.
    bool newerMap = false;
    /// Whether the camera is in a liquid that has a light of its own: the colours above are then that light alone,
    /// while the base and the covers below still tell the lights of the place.
    bool liquidLight = false;

    /// The light everything else is blended over: the light of the whole map, else, on a map that has none, light 1
    /// of the 3.3.5 table. It may be a row of either file, on a map of either kind. `baseParams` is its set for clear
    /// weather, null when it has none with colours. `baseWeight` is what is left of it in the colours above once the
    /// lights of the place are blended over it: 1 where nothing covers the place, 0 inside a sphere, and 0 under a
    /// liquid that has a light of its own.
    const LightRow* baseLight = nullptr;
    const LightParamsRow* baseParams = nullptr;
    float baseWeight = 0.0f;

    static constexpr uint32_t COVERS = 12;
    /// On a map lit by the newer Light table: the spheres that cover the place, the one that covers it most first,
    /// then the light of the whole map when the map has one in the newer table (the base light above, with the
    /// weight 1). None on a map of the 3.3.5 table, and none where no sphere reaches on a map whose base light is
    /// light 1 of the 3.3.5 table: `newerMap` tells the two apart.
    ///
    /// The colours above are the blend of the day and night code: it starts from the base light and blends each
    /// sphere over the result so far, by the weight of the sphere. So the weights do not add up to 1, several can be
    /// 1, and what is left of the base light is `baseWeight`. The covers are what the blend was made of, for a reader
    /// that mixes them its own way.
    ///
    /// Not in the covers, though in the colours: the set of a storm (a cover is the set of clear weather, above or
    /// under water), the zone lights a map gives with its ground, the lights a script puts over another for a time,
    /// and the light of a liquid that has its own. A light whose set of clear weather is not in the tables is in
    /// neither.
    LightCover covers[COVERS];
    uint32_t coverCount = 0;
};

/** The light of the last frame the world updated. */
const LightState& State();

} // namespace DayNight
