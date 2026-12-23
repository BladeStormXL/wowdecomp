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
 * @return false when they do, or when nothing is in a shadow though the setting has some
 */
bool ShadowsCompare(const std::string& scene, const std::string& folder);
