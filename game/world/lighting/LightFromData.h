#pragma once

#include <cstdint>

struct LightParamsRow;
struct LightRow;
struct LightSkyboxRow;
class C3Vector;

/**
 * The light of the rows of the newer tables: Light, LightParams and LightSkybox rows the 3.3.5 files do not have, and
 * the LightData rows that give a set of light its colours hour by hour, where the 3.3.5 files have their bands.
 *
 * A set of light has a few LightData rows, each with a time of day; the colours at a time are those of the row before
 * and of the row after, mixed by where the time is between them, round midnight too. What a row leaves at 0 because
 * newer clients draw it another way gets a colour the 3.3.5 sky, water and shadows can use: the rules are in
 * LoadLightData.
 */
namespace DayNight {

struct CurrentLight;
struct LightCover;

/** Reads the LightData rows once the tables are loaded: which rows each set has, in the order of the day. */
void IndexLightData();

/** Whether the lights of the map are rows of the newer Light table: the 3.3.5 table then has none on it. */
bool MapHasNewerLights(int32_t map);

/**
 * The set of a light: for a light of the newer table the row of the newer LightParams table, which may have the id of
 * another row of the 3.3.5 table; else the row the id finds.
 *
 * @param set    which of the sets of the light
 * @return       null when the light names no row
 */
const LightParamsRow* ParamsOfLight(const LightRow& light, uint32_t set);

/** The skybox of a set, from the same kind of file as the set when both kinds have the id; null for none. */
const LightSkyboxRow* SkyboxOfParams(const LightParamsRow& params);

/**
 * The model of a skybox: its name when the row is of the 3.3.5 file. A row of the newer file names its model by
 * number; its name is then the one the tables of names give, else its own text when that is the path of a model.
 *
 * The archives are asked once for a row: the answer is kept, "none" too.
 *
 * @param out    the path, empty when the row names no model the archives have
 */
void SkyboxModel(const LightSkyboxRow& skybox, char* out, size_t outSize);

/**
 * The lights of the loaded map that cover a place, when they are rows of the newer Light table: see LightCover.
 *
 * @param place    in the axes of the world
 * @param time     in half minutes from midnight
 * @param set      which set of each light
 * @param out      room for `max` lights
 * @return         how many were written
 */
uint32_t LightCoversAt(const C3Vector& place, int32_t time, uint32_t set, LightCover* out, uint32_t max);

/**
 * Fills the light of a set from its LightData rows.
 *
 * @param time    in half minutes from midnight
 * @return        false when the set is a row of the 3.3.5 file, or has no LightData row: the bands are then its light
 */
bool LoadLightData(int32_t time, CurrentLight* light, const LightParamsRow* params);

} // namespace DayNight
