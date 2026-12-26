#pragma once

#include <cstdint>
#include <functional>
#include <vector>
#include "engine/math/C3Vector.h"

/**
 * The world drawn around a camera, with no player, no game object and no game interface.
 *
 * The client's world code asks the active world frame for its camera, so there is one (CGWorldFrame), hidden: its
 * update and its drawing are replaced here by the part of them that needs no player.
 */

class CAaBox;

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
/** Puts the camera elsewhere, for the next WorldDrawFrame. The angles are those of WorldOpen. */
void WorldMoveCamera(const C3Vector& position, float yaw, float pitch);
void WorldClose();
/**
 * What the client draws on the ground after the world, in the next frames: a square of circles of a selected unit, and rows of
 * footprints between them, ahead of the camera as WorldOpen or this left it.
 */
void WorldSetDecals(bool on);

/** Whether our own programs draw the ground of the newer maps where the player has those of the newer client too. For the next frames. */
void WorldSetOwnGround(bool own);

/**
 * Whether the groups of buildings are drawn only where the portals show them, as in the client. Off, every group in view is drawn.
 *
 * @return  false when the program cannot turn them off: that is a debug feature
 */
bool WorldSetPortals(bool on);

/** Whether the ground and the hidden walls of buildings hide what is behind them, as in the client. */
void WorldSetOcclusion(bool on);

/**
 * Puts one building in the open map, read at once; its groups are read as they come into view.
 *
 * @param bounds    the box around it, in the world
 * @return          false for a file that is missing or refused
 */
bool WorldAddBuilding(const char* file, const C3Vector& position, CAaBox& bounds);
/**
 * Makes the land at a place know the building of WorldAddBuilding, as it knows those of the map: what stands there is then on the
 * floors of the building and in its rooms. Once the land is loaded.
 */
void WorldStandInBuilding(const C3Vector& position);
/** What WorldCheckBuildingLines counted. */
struct BuildingLines {
    uint32_t groups = 0;
    uint32_t groupsWithoutTree = 0;
    uint32_t groupsNotRead = 0;
    uint64_t faces = 0;
    uint64_t treeFaces = 0;
    uint64_t lines = 0;
    uint64_t hits = 0;
    /// The slow answer is nearer: a face the walk of the tree passed by.
    uint64_t grazed = 0;
    /// Any other difference: a fault.
    uint64_t different = 0;
    /// What the building has to light its groups: the flags and the ambient colour of its root, how many groups
    /// are lit as inside, how many have vertex colours, a second set, an ambient colour of their own, and the sum
    /// of the red, green and blue of the first colours with their number.
    uint32_t rootFlags = 0;
    uint32_t rootAmbient = 0;
    uint32_t groupsInside = 0;
    uint32_t groupsWithColors = 0;
    uint32_t groupsWithColors2 = 0;
    uint32_t groupsWithOwnAmbient = 0;
    uint64_t colorSum = 0;
    uint64_t colorCount = 0;
    /// The light on what stands on the floors of the rooms of a newer building: how many floors were asked, how many
    /// receive a lamp, how many differ from the rule of the walls at the same point, and the sum of the brightest colour of each.
    uint32_t floors = 0;
    uint32_t floorsWithLamps = 0;
    uint32_t floorsDifferent = 0;
    uint64_t floorSum = 0;
};

/**
 * Asks every group of the building of WorldAddBuilding where lines hit it, each group read first, and asks the same
 * of a slow reference that tests every face the tree of the group names.
 *
 * @param count    lines for the whole building; 16 a group at least
 * @return         false without a building
 */
bool WorldCheckBuildingLines(uint32_t count, BuildingLines& lines);
/**
 * A point in the liquid of the first group of the building that has one, each group read first.
 *
 * @return    false for a building without a liquid
 */
bool WorldBuildingLiquidPoint(C3Vector& point);
/**
 * A place to stand in the building and the way to look from there: over the middle of a floor, towards the most distant wall.
 *
 * @param group    the place is in this one; -1 for the largest of those lit as inside, or the largest of all without any
 * @param yaw      as for WorldOpen
 * @return         false when no floor is found
 */
bool WorldBuildingInsidePoint(int32_t group, C3Vector& point, float& yaw);
/** Prints what the program holds in memory and on the card, with name. After the files are read and the frames in flight are done. */
void WorldPrintMemory(const char* name);
/** Prints the light of the place as the client reads it from its data, of 255, and the fog. */
void WorldPrintLight(const char* name);
/** How far the camera sees, at least. */
void WorldSeeAsFarAs(float distance);

/**
 * The clouds. The client draws some rows of their texture in each frame, whatever its time, so what they show depends on how many
 * frames came before. The rows the next frame starts with, which one it shows, and what it goes on from:
 */
struct WorldClouds {
    uint32_t row = 0;
    uint32_t frame = 0;
    uint32_t texture = 0;
    std::vector<float> lastRow;
};

WorldClouds WorldGetClouds();
/** Has the next frame draw the same rows as the one before which they were read. */
void WorldSetClouds(const WorldClouds& clouds);
/** Has the clouds start again, whatever was drawn before. Both their textures have to be redrawn after it. */
void WorldResetClouds();
/** Has the next frame draw all the rows of the texture that is not shown, and show it. */
void WorldRedrawClouds();
/**
 * Has the next frame draw the shadow maps anew. The client keeps them while nothing moves, and those of the load were drawn in
 * steps, at places that depend on when each file came.
 */
void WorldRedrawShadows();
/** After WorldRedrawClouds and a frame: has those to come draw the same rows in every run, from this one on. */
void WorldStartClouds(uint32_t row);

/**
 * Updates and draws the world into the current render target, the world's time moved by elapsedSec.
 *
 * @param after  called once it is drawn, its view and its projection still set
 */
void WorldDrawFrame(float elapsedSec, const std::function<void()>& after = {});
