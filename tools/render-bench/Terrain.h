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
