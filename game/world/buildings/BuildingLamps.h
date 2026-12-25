#pragma once

#include <vector>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/math/C3Vector.h"

class C44Matrix;
class CM2Light;
struct BuildingLamp;

/**
 * The lamps of the client for programs whose lamps shine another way.
 *
 * The client weakens a lamp by one over a polynomial of the distance, without an end, and adds what it gives to a colour as it is shown.
 * The programs add linear light, and theirs falls as a square: whole in the lamp, nothing from some distance on. A few of theirs in one
 * place, each with an end of its own, together come near to one of the client's brought to linear light, as the ground has it. What stays
 * different is how a lamp lights what it falls on at a slant: the programs take the cosine as it is, the ground its power 2.2.
 *
 * @param light     a point light
 * @param place     of it, relative to ModernPrograms::Frame::origin
 * @param[out] lamps  what stands for it is added at the end: nothing for one that gives no light. One that never gets weaker lights all it is
 *                    given to in the game; here it ends as well, at 100 yards
 */
void AddBuildingLamps(const CM2Light& light, const C3Vector& place, std::vector<ModernPrograms::BuildingLamp>& lamps);

/**
 * A lamp of the files of a building, as they are: they are made for these programs. Their strength is held to linear light.
 *
 * @param toWorld  of the building, relative to ModernPrograms::Frame::origin
 */
void AddBuildingLamp(const BuildingLamp& lamp, const C44Matrix& toWorld, std::vector<ModernPrograms::BuildingLamp>& lamps);

/// The most AddBuildingLamps adds for one light.
constexpr uint32_t BUILDING_LAMPS_OF_A_LIGHT = 3;
