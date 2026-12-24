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
 * @return    false when a reader refused a file of the archives, or a damaged copy was accepted and is not safe
 */
bool TerrainCheck(uint32_t damagedSeconds);

/**
 * Checks the ground of the open map against the heights of its files, around a point: a line straight down through
 * each height of each chunk within reach must stop at that height, on the edges of the chunks too, and a line through
 * the middle of a cell that is a hole must not stop. Prints the counts.
 */
void TerrainCheckGround(const char* scene, float x, float y, float reach);
