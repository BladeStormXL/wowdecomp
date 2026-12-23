#pragma once

#include <string>

/**
 * The shadow maps of a scene, read by the program of the game and by ours: both draw the same ground and the same balls where the
 * scene has its own ground, and the two pictures are compared. The maps, their matrices and their settings are those the client
 * made for the frame.
 *
 * To be called right after the world is drawn, while its view and its projection are set. The picture on the screen is lost.
 *
 * @param folder  where the pictures go when they differ
 * @return false when they do
 */
bool ShadowsCompare(const std::string& scene, const std::string& folder);

/**
 * To be called after the last scene: two pictures with no shadow in them are alike whatever the programs do with the maps.
 *
 * @return false when the setting has shadows and no scene of the run had one outside, or none had one inside
 */
bool ShadowsProved();
