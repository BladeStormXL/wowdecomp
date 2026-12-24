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
 * One light of the newer tables that covers the place: its rows, how much of the place it covers, and what its
 * LightData rows give at the time of day, column by column and as the files have them. Nothing here is blended with
 * another light, and nothing is given a value the rows do not have: a column that is 0 in the rows is 0 here, so
 * "not given" can be told from a colour or a distance.
 */
struct LightCover {
    const LightRow* light = nullptr;
    const LightParamsRow* params = nullptr;
    /// The skybox of the set; null for none.
    const LightSkyboxRow* skybox = nullptr;
    /// 1 inside the sphere of the light, down to 0 at its outer edge; 1 for the light of the whole map.
    float weight = 0.0f;
    /// False when the set has no LightData row: `data` is then all 0.
    bool hasData = false;
    /// The columns at the time of day, between the row before and the row after: a colour is mixed part by part
    /// and stays 0x00RRGGBB, a number is mixed, a file and the columns nothing names yet are those of the nearer row.
    /// `id` is the row before, `time` the time asked.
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
 * Written once a frame by DayNight::SetColors, on the thread that updates the world; read on that thread, after it.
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
    float shadowOpacity = 0.0f;
    float glow = 0.0f;
    /// The id of the LightSkybox row with the most weight, or 0.
    uint32_t skybox = 0;
    /// The Light row and the LightParams row with the most weight in the blend; 0 when the map has no light.
    uint32_t lightId = 0;
    uint32_t paramsId = 0;

    /// The way the light of the sun travels, of length 1, in the axes of the world, from the time of day.
    C3Vector sunDirection;

    static constexpr uint32_t COVERS = 12;
    /// On a map lit by the newer Light table: the lights that cover the place, the one that covers it most first, the
    /// light of the whole map last when the map has one. The colours above are the blend of the day and night code;
    /// these are what it was made of, for a reader that mixes them its own way. None on a map of the 3.3.5 table.
    /// The set is the one for clear weather, above or under water; the storm is not in it.
    LightCover covers[COVERS];
    uint32_t coverCount = 0;
};

/** The light of the last frame the world updated. */
const LightState& State();

} // namespace DayNight
