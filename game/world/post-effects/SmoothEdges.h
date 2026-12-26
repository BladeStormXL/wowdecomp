#pragma once

/**
 * Has the edges of the picture of the world smoothed by the programs of the player's files (EdgeSmoothingRenderer.h), on every map.
 *
 * Choices of the player, read each frame: ffxAntiAliasingMode (0 off, 4 on; the other values smooth nothing), CMAA2Quality (0 to 3),
 * CMAA2ExtraSharpness and CMAA2HalfFloat. Off, or without the programs, the picture stays as it is and no memory is taken.
 */
namespace SmoothEdges {

/** Once, with the other settings of the world. */
void Register();

/**
 * Smooths what the back buffer holds: once the world is drawn with its glow, before the names, the texts and the interface, whose
 * letters would lose their corners.
 */
void Draw();

} // namespace SmoothEdges
