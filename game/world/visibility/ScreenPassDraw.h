#pragma once

class BuildingScene;

/**
 * Has the passes over the screen drawn on the newer maps (ScreenPassRenderer.h): the occlusion of the corners, the mask of the shadows and
 * the picture of the lamps, which the programs of the player's files read for the ground and the solid surfaces of the newer buildings.
 *
 * They are choices of the player, read each frame: ssao (0 to 4) and ssaoBlur (0 to 2) for the occlusion, shadowMode (0 for no shadow of
 * the sun in the mask) and shadowBlendCascades, localLights and lightBufferPacked for the picture of the lamps, and prepassDepthEqual for
 * how the colours are tested after the prepass. With all three passes off, on an older map, or without the programs, nothing is asked of
 * the device: no picture is made, and the view is drawn as without them. On the main thread.
 */
namespace ScreenPassDraw {

/** Once, with the other settings of the world. */
void Register();

/**
 * Before the ground of a view is made ready: asks the device whether the passes are drawn for it.
 *
 * @return true when they are: the colours of the ground and the buildings wait for Draw
 */
bool Open();
/// Open said yes for the view being drawn.
bool IsOpen();
/// The settings ask for the occlusion.
bool HasOcclusion();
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
