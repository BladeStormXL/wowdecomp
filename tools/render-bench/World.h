#ifndef TOOLS_RENDERBENCH_WORLD_H
#define TOOLS_RENDERBENCH_WORLD_H

#include <cstdint>
#include "Engine/Source/Tempest/C3Vector.h"

/**
 * The world drawn around a camera, with no player, no game object and no game interface.
 *
 * The client's world code asks the active world frame for its camera, so there is one (CGWorldFrame), hidden: its
 * update and its drawing are replaced here by the part of them that needs no player.
 */

/** What a scene shows beside the place and the time. */
struct WorldLook {
    /// WEATHER_EFFECT_*, at its strongest.
    uint32_t weather = 0;
    /// An ID of ScreenEffect.dbc; 0 for the usual glow.
    int32_t screenEffect = 0;
    /// The part of the window the world is drawn in, 0 to 1 from its bottom left corner.
    float left = 0.0f;
    float right = 1.0f;
    float bottom = 0.0f;
    float top = 1.0f;
};

/** Creates the world frame. After CWorld::Initialize, in the interactive event context. */
void WorldInitialize();
void WorldShutdown();

/** The map's ID from its ID in digits or its folder's name (Map.dbc); -1 for none. */
int32_t WorldFindMap(const char* name);

/**
 * Opens a map and puts the camera in it.
 *
 * @param yaw          in radians, from north (+X) towards west (+Y)
 * @param pitch        in radians, up from the horizon
 * @param timeOfDay    in minutes since midnight
 */
bool WorldOpen(int32_t mapId, const C3Vector& position, float yaw, float pitch, int32_t timeOfDay, const WorldLook& look);
/** Puts the camera elsewhere, for the next WorldDraw. The angles are those of WorldOpen. */
void WorldMoveCamera(const C3Vector& position, float yaw, float pitch);
void WorldClose();

/** Updates and draws the world into the current render target, the world's time moved by elapsedSec. */
void WorldDraw(float elapsedSec);

#endif
