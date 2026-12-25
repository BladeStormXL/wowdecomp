#pragma once

#include <cstddef>
#include <cstdint>

struct LightDataRow;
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
 * newer clients draw it another way gets a colour the 3.3.5 sky, water and shadows can use, row by row and before the
 * two are mixed: the rules are in LightFromData.cpp, at Filled.
 *
 * A light is blended only with sets that have colours: SetsOfLight is the one place that chooses them, for the blend
 * of the frame and for the covers alike.
 */
namespace DayNight {

struct CurrentLight;
struct LightCover;

/** The sets a light is blended with, for a camera above or under water. */
struct LightSets {
    /// The set of clear weather. Null when the light has none with colours: the light is then left out.
    const LightParamsRow* clear = nullptr;
    /// The set of a storm. Null when the light has none with colours: a storm then leaves the light as it is.
    const LightParamsRow* storm = nullptr;
};

/** Reads the LightData rows once the tables are loaded: which rows each set has, in the order of the day. */
void IndexLightData();

/** Whether the lights of the map are rows of the newer Light table: the 3.3.5 table then has none on it. */
bool MapHasNewerLights(int32_t map);

/**
 * The set of a light: for a light of the newer table the row of the newer LightParams table, which may have the id of
 * another row of the 3.3.5 table; else the row the id finds. A row counts only when it has colours: LightData rows
 * for a row of the newer file, bands for a row of the 3.3.5 file.
 *
 * @param set    which of the sets of the light
 * @return       null when the light names no set (0), a set no table has, or one without colours
 */
const LightParamsRow* ParamsOfLight(const LightRow& light, uint32_t set);

/** The set of an id of the 3.3.5 client, as a liquid names its light; null when no table has it with colours. */
const LightParamsRow* ParamsOfId(uint32_t id);

/**
 * The sets a light is blended with. Under water a light that has no set for it takes its set above water. A light
 * that has no set for a storm, above or under water, keeps its set of clear weather in a storm. A light with no set
 * of clear weather is left out, and the console says so once for the light.
 */
LightSets SetsOfLight(const LightRow& light, bool underWater);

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
 * The lights of the loaded map that cover a place, when they are rows of the newer Light table: see LightCover. Their
 * `share` is left at 0: it is known once the lights are blended.
 *
 * @param place         in the axes of the world
 * @param time          in half minutes from midnight
 * @param underWater    whether the camera is in a liquid: the set is then the one under water
 * @param out           room for `max` lights
 * @return              how many were written
 */
uint32_t LightCoversAt(const C3Vector& place, int32_t time, bool underWater, LightCover* out, uint32_t max);

/** The bits of LightColumn of the columns that are not 0 in a row. */
uint64_t GivenColumns(const LightDataRow& row);

/**
 * The columns between two rows, as LightCover::data has them.
 *
 * @param t        how far from the first row to the second, from 0 to 1
 * @param given    out: as LightCover::given
 */
LightDataRow ColumnsBetween(const LightDataRow& before, const LightDataRow& after, float t, uint64_t& given);

/**
 * Fills the light of a set from its LightData rows.
 *
 * @param time    in half minutes from midnight
 * @return        false when the set is a row of the 3.3.5 file: the bands are then its light. A set of the newer
 *                file without a LightData row gives false too, and has no light: ParamsOfLight never returns one.
 */
bool LoadLightData(int32_t time, CurrentLight* light, const LightParamsRow* params);

} // namespace DayNight
