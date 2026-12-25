#pragma once

#include <cstdint>
#include <vector>
#include "engine/math/CImVector.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/buildings/BuildingScene.h"

/**
 * How the stock buildings are lit, for the programs of the player's files.
 *
 * A stock root is of one of two kinds. With UNIFIED_RENDER the colours of the vertices are a light that is added to that of the sun and of
 * the rooms, as in the newer files. Without it they are what multiplies the light of the day, and in the rooms they are the light, the
 * ambient colour of the root in them. The programs only add colours: such a room is exact with an ambient colour of black, and such an
 * outside is drawn without its colours, which are plain in nearly all of the files.
 *
 * The colours of BuildingGroup stay those the programs of the game read.
 */
namespace StockBuildingLight {

/** What the first colours of a group are for the programs. */
enum class Colors : uint8_t {
    /// Black everywhere, and all of the vertices in a room, or outside.
    Room,
    Outside,
    /// MakeColors has them.
    OfVertices,
};

Colors ColorsOf(const BuildingRoot& root, const BuildingGroup& group);

/**
 * The first colours of all vertices: the light made in advance, and in the alpha how much of the light is that of outside. The group has to
 * be faded toward its doors already (CMapObj::AttenTransVerts): there the alpha is the one it was given, so that a wall goes from the one
 * light to the other where the game has it.
 */
std::vector<CImVector> MakeColors(const BuildingRoot& root, const BuildingGroup& group);

/** The light of a batch, and what the flags of its material do to it. */
struct BatchLight {
    BuildingScene::GroupLight light;
    BuildingScene::SurfaceUse use;
};

/**
 * As the game draws the batch. A batch between inside and outside is drawn in two passes there and in one here, in the fog of outside.
 *
 * @param batch       below the number of batches of the group that are drawn (DrawnBatches)
 * @param hasRoomFog  the group is seen in the fog of the rooms
 */
BatchLight LightOf(const BuildingRoot& root, const BuildingGroup& group, uint32_t batch, bool hasRoomFog);

/// The first batches of a group are drawn: all of them, but in a group without colours of a root without UNIFIED_RENDER.
uint32_t DrawnBatches(const BuildingRoot& root, const BuildingGroup& group);

} // namespace StockBuildingLight
