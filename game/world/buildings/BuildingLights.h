#pragma once

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/world/buildings/BuildingData.h"

/**
 * The lamps of the newer buildings: the lights of the root that a group names, and the ones a group has itself. Their light is not in
 * the colours of the vertices. The older lights (BuildingRoot::lights) are, and are none of these.
 *
 * They shine by day as by night. A lamp of another doodad set than the first is left out: no file has one, and the light of the
 * vertices is made once for all the placed copies of a building. Its second colour, its flicker, the texture it projects and its
 * shadow are not looked at.
 *
 * All is in the space of the building, in yards. Nothing here keeps or changes anything: any thread may ask.
 */

/** A lamp of either kind, made ready. Every number of it is finite, whatever the file holds. */
struct BuildingLamp {
    C3Vector position;
    /// Times its strength. 1 is a surface that shows its texture as it is.
    C3Vector color;
    /// All of its light up to start, none from end on. A lamp that ends before it starts gives all of it up to end.
    float start = 0.0f;
    float end = 0.0f;
    /// Nothing farther than this is lit; more than end for a spot, whose light fades with the distance along its axis.
    float reach = 0.0f;
    bool spot = false;
    C3Vector axis;
    /// The cosines of the angles from the axis where its light starts to fade and where it ends.
    float cosInner = 0.0f;
    float cosOuter = 0.0f;
    float falloff = 0.0f;

    bool operator==(const BuildingLamp&) const = default;
};

/**
 * The lamps that shine in a group. One with a number that is not finite, without light or without reach is left out.
 *
 * @param rootLights  BuildingRoot::newLights
 */
std::vector<BuildingLamp> BuildingLamps(std::span<const BuildingNewLight> rootLights, const BuildingGroup& group);

/**
 * What a surface receives from lamps: for each colour, the sum of the squares. WithLamps has it join the other light.
 *
 * @param normal  of length 1
 */
C3Vector LampSquares(std::span<const BuildingLamp> lamps, const C3Vector& point, const C3Vector& normal);

/**
 * The light of a surface that has another light and lamps: the root of the sum of the squares, so that a lamp shows in the dark and
 * hardly does where it is bright already. The programs say the same in WithLamps of Building.hlsli.
 *
 * @param light    1 is a surface that shows its texture as it is
 * @param squares  of LampSquares or BuildingLightAt
 */
inline C3Vector WithLamps(const C3Vector& light, const C3Vector& squares) {
    const auto join = [](float a, float square) { return std::sqrt(a * a + square); };
    return C3Vector(join(light.x, squares.x), join(light.y, squares.y), join(light.z, squares.z));
}

/**
 * The lamps at one point of a group, for what stands in it.
 *
 *     light = WithLamps(ambient + colour of the floor * 2, BuildingLightAt(root, group, point, C3Vector(0, 0, 1)))
 *
 * The caller holds the result to what it can show. It is never negative, nor anything but a finite number. The cost grows with the
 * lamps of the group (about a hundred at most): once a model and not once a vertex, where BuildingLamps is asked first.
 *
 * @param group   the group the point is in, of that root; both have to live until it returns
 * @param point   in the space of the building
 * @param normal  what the light falls on, of length 1, in the same space
 * @return        for each colour, the sum of the squares; 0 without lamps
 */
inline C3Vector BuildingLightAt(const BuildingRoot& root, const BuildingGroup& group, const C3Vector& point, const C3Vector& normal) {
    return LampSquares(BuildingLamps(root.newLights, group), point, normal);
}

/**
 * The light of the lamps on each vertex of a group, as its buffer has it: half of it, 255 for twice what shows a texture as it is.
 *
 * @return  empty when no vertex receives any
 */
std::vector<CImVector> BuildingLampColors(std::span<const BuildingNewLight> rootLights, const BuildingGroup& group);

/** Whether the group or the root has lamps that are left out for their doodad set. */
bool HasLampsOfOtherSets(const BuildingRoot& root);
bool HasLampsOfOtherSets(const BuildingGroup& group);
