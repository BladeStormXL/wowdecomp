#pragma once

#include <cstdint>

/**
 * The light of the day and night code at many places, as text: one line a question, every colour as its bytes and
 * every number as its bits. Two builds that answer the same give the same file, byte for byte.
 *
 * The questions are the same in every run: they come from the rows of the light table and from a generator of their
 * own. Each one names a map, a place, a time of day, how strong the storm is, whether the camera is under water, the
 * far clip and the kind of fog; some add zone lights. The answer is what the place gets before the camera's own
 * liquid and flash are applied: the bands, then the two lights and the shadow colour made of them. Every sixteenth
 * question asks one set of light parameters alone.
 *
 * @param path     the file written
 * @param count    how many questions
 * @return         false when the file cannot be written
 */
bool LightAnswersWrite(const char* path, uint32_t count);

/**
 * The light of ten places of each map at four hours, as text: the light the day and night code gives, and beside it
 * the light a second rule gives from the rows of the newer tables alone. The second rule takes the sphere that
 * covers the place most and mixes it over the light of the whole map; the day and night code blends every sphere
 * that reaches the place, one after the other, over the light of the whole map or over the light of a map without
 * one. Where the two differ, the lines show by how much. The fog is told in both fog modes, with what it leaves of a
 * colour at four distances.
 *
 * @param path    the file written
 * @param maps    the maps, by number or by the name of their folder, with commas between them
 * @return        false when the file cannot be written
 */
bool LightPlacesWrite(const char* path, const char* maps);

/**
 * The light of the frame at every light of a map, read from the state the world publishes (DayNight::State) after
 * the day and night code has updated a frame the way the world asks it to: at the middle and in the ring of each
 * sphere, in clear weather and in a storm, above and under water, at eight times of the day, then at a place no
 * sphere reaches and, for a few lights, in a liquid that has a light of its own. No map is loaded: the lights are
 * those of the table. All of it is asked in both fog modes, and a few lights with each set a base light has in place
 * of the light, as for a ghost.
 *
 * Each frame is checked: the numbers are numbers, the direction of the sun is of this frame and of length 1, each id
 * has its row, the colours are those the blend gives when it is asked step by step, the covers and the base light
 * are what the rows of the place say, the share of each cover is what is left of its light in the blend, the fog has
 * the shape of its mode. The covers are asked between the rows of every set of the map too, and the curve of the fog
 * by height at the rows of every set of the table, where it must not jump. Every cover with data has its two rows and
 * a part from 0 to 1 between them, with rows past the end of the day too. The fog of every set with a density is
 * compared with what the density means. The file has one line a frame, the same for two builds that answer the same,
 * and before them how many sets of LightData have a column that is 0 in a row and a value in the next.
 *
 * @param path    the file written
 * @param map     the map, by number or by the name of its folder
 * @param less    empty, or a table to load again first without its newer file: "LightParams", "LightData" or
 *                "LightSkybox"; with ":refused" after the name the newer file is there with a layout number its
 *                reader was not written for
 * @return        false when the file cannot be written, or a frame is not as it must be
 */
bool LightFramesWrite(const char* path, const char* map, const char* less);
