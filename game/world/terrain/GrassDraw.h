#pragma once

class CDetailDoodadInst;
class CMapChunk;

/**
 * Has the grass and the flowers of the ground, on the maps of CMap::DrawsNewer, drawn with the programs of the player's files
 * (GrassRenderer.h): they take the light, the shadows and the fogs of the ground they stand on, the light of the lamps, and sway in the wind.
 *
 * On a map of the older files the plants stay those of CMapChunk::CreateDetailDoodads: the same models at the same places, turned and as
 * large as they are there. On a map of the newer files they are those its rows name (GroundPlants.h), when the player has these rows.
 *
 * What a chunk has is kept by its CDetailDoodadInst, which the culling, the ageing and the unloading of the world handle as they always did:
 * the plants on the card go with it.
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

/**
 * For a chunk in view, near enough for grass: gives the view the plants the newer rows name for it.
 *
 * @return false where these rows are not used: the plants are then to be those of the game
 */
bool Keep(CMapChunk& chunk);
/// The plants of a chunk are going.
void Forget(const CDetailDoodadInst& plants);
/// Draws the grass of the view, CSortTable::visDetailDoodadList. @return false when the game is to draw it
bool Draw();

} // namespace GrassDraw
