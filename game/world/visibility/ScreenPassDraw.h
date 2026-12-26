#pragma once

class BuildingScene;

/**
 * Has the passes over the screen drawn on the maps of CMap::DrawsNewer (ScreenPassRenderer.h): the occlusion of the corners, the mask of the
 * shadows and the picture of the lamps, which the programs of the player's files read for the ground and the solid surfaces of the
 * buildings.
 *
 * What the programs of the game draw on such a map, a group of a building, a model or a chunk of ground, is not in the prepass. It reads no
 * picture of the passes, and where it is the nearest thing these hold what is behind it or that nothing is there: it is neither darkened by
 * what it hides nor does it darken what is beside it, and mist does not fade against it.
 *
 * They are choices of the player, read each frame: ssao (0 to 4) and ssaoBlur (0 to 2) for the occlusion, shadowMode (0 for no shadow of
 * the sun on the ground and the walls, with the passes or without) and shadowBlendCascades, localLights and lightBufferPacked for the
 * picture of the lamps, prepassModels for the models in the prepass, DepthBasedOpacity for what fades against the depth of the prepass,
 * and prepassDepthEqual for how the colours are tested after the prepass. With localLights at 0 each surface finds
 * its lamps itself as long as no other pass is drawn; with one drawn the lamps are in their picture. With all three passes off, on a
 * map the programs of the game draw, in a view that is a part of the target, or without the programs, nothing is asked of the device: no
 * picture is made, and the view is drawn as without them: there is then no depth either for DepthBasedOpacity to fade anything against. On
 * the main thread.
 */
namespace ScreenPassDraw {

/** Once, with the other settings of the world. */
void Register();

/// Whether the next view may have a prepass with models in it: they are then to be culled before the ground is drawn.
bool AsksForModels();
/// The same, and the view before had its depth: the next one then most likely has it too, whatever DepthBasedOpacity says.
bool ExpectsDepth();

/**
 * Before the ground of a view is made ready: asks the device whether the passes are drawn for it.
 *
 * @return true when they are: the colours of the ground and the buildings wait for Draw
 */
bool Open();
/// Open said yes for the view being drawn.
bool IsOpen();
/// The setting shadowMode: whether the programs of the player's files give the ground and the walls the shadow of the sun, by the mask or
/// without it.
bool ShowsSunShadows();
/// The settings ask for the occlusion.
bool HasOcclusion();
/// The setting prepassModels: the models drawn by the programs of the player's files give their depth and normal to the prepass.
bool HasModels();
/// What was in the prepass is drawn where its depth is equal.
bool TestsDepthEqual();

/**
 * Opens the prepass, with the ground in it. The caller draws the rest of it, then calls End.
 *
 * @return false without a prepass: there are no passes in this frame
 */
bool Begin();
/** Closes the prepass and draws the passes, for the view and the light of a scene. */
void End(BuildingScene& scene);
/** The view is drawn, or will not be. */
void Close();

} // namespace ScreenPassDraw
