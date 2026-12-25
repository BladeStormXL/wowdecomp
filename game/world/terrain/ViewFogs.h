#pragma once

#include "game/world/terrain/GroundFogs.h"

/**
 * The fogs of the view that is drawn now, for programs with a fog of their own: what the ground and the newer buildings take, each with the
 * same numbers, so that a wall and the ground at its foot go into the fog together. Between DayNight::UpdateFog and the end of the frame.
 */

/**
 * Those of the lights of the place, together with the one of the room the camera is in, or the fog of the client alone where something
 * else gives it.
 *
 * @return one that shows nothing when the client draws none
 */
GroundFogList MakeViewFogs();

/**
 * Those of the rooms that have a fog of their own while the camera is in the building. The shares have a sum of 1.
 *
 * @return none where such a room has the fogs of the view
 */
GroundFogList MakeRoomFogs();
