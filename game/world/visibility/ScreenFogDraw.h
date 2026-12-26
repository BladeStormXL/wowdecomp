#pragma once

/**
 * Has the bodies of fog of a map (MapFogs.h) drawn with the programs of the player's files, lit by the sun and the lamps
 * (ScreenFogRenderer.h), on the maps of CMap::DrawsNewer.
 *
 * The fog by distance and height is not among them: each program that draws a thing has it in its own colours (ViewFrame). This one adds what
 * the bodies hold and nothing else, over the solid things and the sky, and the things that blend read it by themselves: no fog is there
 * twice, and a view with no body in reach is drawn as without this.
 *
 * They are choices of the player, read each frame: volumeFog, volumeFogLevel (the bodies of a higher level are left out),
 * graphicsComputeEffects (0 for none, 1 to 4 for how fine the fog is), volumeFogBlend, volumeFogShadows, volumeFogLamps and volumeFogBoxes (the
 * bodies that are boxes, left out by default: how thick they are is not known). Without a body in
 * reach, with the fog off or without the passes over the screen (ScreenPassDraw.h), whose depth it reads, nothing is asked of the device and
 * no memory is taken. On the main thread.
 */
namespace ScreenFogDraw {

/** Once, with the other settings of the world. */
void Register();

/**
 * Before anything of a view is made ready, once ScreenPassDraw::Open said yes for it: asks the device for the fog. What is made ready
 * afterwards is told to read it.
 */
void Open();
/** After the passes over the screen of the view: works the fog out. */
void Fill();
/// Whether Draw has a fog to lay over this view.
bool WillDraw();
/** After the solid things, the sky and the plants of the view, before the first thing that is seen through: lays the fog over them. */
void Draw();

} // namespace ScreenFogDraw
