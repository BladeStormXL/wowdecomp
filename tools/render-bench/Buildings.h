#pragma once

#include <cstdint>
#include <span>
#include "game/world/buildings/BuildingData.h"

struct C3Segment;

/**
 * Reads every building of the open archives with the client's readers, roots then groups, and prints the counts and
 * each refusal with its reason. Then, for damagedSeconds, reads copies of them damaged in memory: a reader must refuse
 * or accept each one without reading outside it, and what it accepts must be safe to use. Each copy ends where a page
 * that cannot be read starts, so a read past its end stops the program. What is accepted is then used as the client
 * uses it: its corners are copied into a block of the size the device is asked for, which ends at such a page too, and
 * every number that names something else is followed.
 *
 * @return    false when a reader refused a file of the archives
 */
bool BuildingsCheck(uint32_t damagedSeconds);

/**
 * The answer of a group to a line by the slow way: every face of the list is tested, with the rules of the query for
 * the faces it skips.
 *
 * @param faces       the faces the tree of the group names, each once
 * @param materials   of the root; null when no face has one
 * @param distance    in: how much of the line counts, 0 to 1; out: where the nearest face is hit
 */
bool BuildingSlowIntersect(const BuildingGroup& group, std::span<const uint32_t> faces, const BuildingMaterial* materials, const C3Segment& line, uint16_t ignore, float& distance);
