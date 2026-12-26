#pragma once

#include <optional>

class CImVector;

/**
 * Has the sky of the maps of CMap::DrawsNewer drawn with the programs of the player's files (SkyRenderer.h): the dome with the glow of the
 * sun, the clouds, the sun and the moons and the band of fog, and between them the models of the sky, the stars and the sky boxes. It takes the
 * light of the frame from the day and night code (DayNight), which keeps what it always had: where the sun and the moons are, the
 * picture of the clouds, which sky boxes there are and how much each weighs.
 *
 * They are choices of the player, read each frame: modernSky (0 for the sky of the game) and, for each part, sky, domeOnly, skyBoxes,
 * skyClouds, planets, stars, sunGlow and dither. Nothing waits: a view with a part that is not ready has the sky of the game. On the main
 * thread.
 */
namespace SkyDraw {

/** Once, with the other settings of the world. */
void Register();

/// The colour the picture is cleared to when the player wants no sky at all; nothing where a sky is drawn.
std::optional<CImVector> PlainColour();

/// Whether the settings of the player leave the sun and the moons in the sky. The sky of the game always has them.
bool HasPlanets();

/**
 * Plans the sky of the view that is drawn now and makes it ready, once the light of the frame is worked out and the view is set.
 *
 * @return false for a map, a device or a player without these programs, and while one of them is on its way: the sky of the game is
 *         then to be drawn
 */
bool Open();
/// The sky Open said yes to, in the viewport and the scissor of now: after the solid things, before what lets it through.
void Draw();

} // namespace SkyDraw
