#pragma once

#include <cstdint>

/**
 * Reads every map, every tile and every low detail of the open archives with the client's readers, and prints the
 * counts and each refusal with its reason. Then, for damagedSeconds, reads copies of them damaged in memory: a reader
 * must refuse or accept each one without reading outside it, and what it accepts must be safe to use. Each copy ends
 * where a page that cannot be read starts, so a read past its end stops the program. What is accepted is then used as
 * the client uses it: every number that names something else is followed, and the weights of every layer are walked
 * as the drawing walks them.
 *
 * @param layersOf    part of the name of a tile, in small letters: the layers of each of its chunks are printed
 * @return    false when a reader refused a file of the archives, or a damaged copy was accepted and is not safe
 */
bool TerrainCheck(uint32_t damagedSeconds, const char* layersOf = nullptr);

/**
 * Checks the ground of the open map against the heights of its files, around a point: a line straight down through
 * each height of each chunk within reach must stop at that height, on the edges of the chunks too, and a line through
 * the middle of a cell that is a hole must not stop. Prints the counts.
 */
void TerrainCheckGround(const char* scene, float x, float y, float reach);

/**
 * Places a building at size 1, 2 and 0.5 at a place of the loaded map, and asks it the questions whose answers
 * are lengths of the world: the height under a line, the light of a room, the sound of a liquid, the fog from inside.
 * The answers must agree with the size. Prints the counts.
 *
 * @return    false when an answer does not agree, or the building could not be placed
 */
bool TerrainCheckSizes(const char* file, float x, float y, float z, uint32_t count);

/** Says so when the ground of the loaded map is over the camera of a scene: such a picture shows the ground from below. */
void TerrainCheckCamera(const char* scene, float x, float y, float z);
