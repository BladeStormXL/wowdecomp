#pragma once

#include <cstdint>

class CMapChunk;

/**
 * Has the grass and the flowers of the ground, on the maps of CMap::DrawsNewer, drawn with the programs of the player's files
 * (GrassRenderer.h): they take the light, the shadows and the fogs of the ground they stand on, the light of the lamps, and sway in the wind.
 *
 * On a map of the older files the plants stay those of CMapChunk::CreateDetailDoodads: the same models at the same places, turned and as
 * large as they are there. On a map of the newer files they are those its rows name (GroundPlants.h), when the player has these rows.
 *
 * A layer whose effect only the older rows have keeps the plants the game sets on it, and without the newer rows the whole map does.
 *
 * What a chunk has is kept by its place on the map, longer than its CDetailDoodadInst, which the game frees soon after it went out of view:
 * who turns around finds the plants there. Without memory for them the game draws the view of an older map as before; GrassRoom
 * says when the card is asked again, and how many plants are kept from then on.
 *
 * They are choices of the player, read each frame: modernGrass (0 for the grass of the game), groundEffectDensity and groundEffectDist as the
 * grass of the game has them, groundEffectFade, modernGrassFarDensity, modernGrassShadows, modernGrassLamps, modernGrassLampSize and
 * modernGrassWind. Nothing waits: a view that is not ready has the grass of the game. On the main thread.
 */
namespace GrassDraw {

/** Once, with the other settings of the world. */
void Register();
/// Lets go of the models of the newer rows, before the scene of the models goes.
void Destroy();
/// Once the chunks of the map are gone.
void Unload();
/// The density, the distance or the rows changed: all plants are to be made again.
void Clear();
/// A new culling starts.
void StartView();

/**
 * For a chunk in view, near enough for grass: gives the view the plants the newer rows name for it.
 *
 * @return false when the game is to set plants on it first: where these rows are not used, or for a layer they do not know
 */
bool Keep(CMapChunk& chunk);
/// Draws the grass of the view, CSortTable::visDetailDoodadList. @return false when the game is to draw it
bool Draw();

/** What became of the last view. */
struct Counts {
    /// The chunks near enough for grass.
    uint32_t chunks = 0;
    /// Those whose plants are not there yet though they would be seen, and those far enough to have faded nearly out.
    uint32_t waiting = 0;
    uint32_t fadedWaiting = 0;
    /// The plants set in this frame.
    uint32_t set = 0;
    /// The game drew it.
    bool isFormer = false;
};

const Counts& LastView();

} // namespace GrassDraw
