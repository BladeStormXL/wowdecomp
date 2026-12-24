#pragma once

#include <cstdint>
#include <string>

/**
 * Real models drawn in groups by our own programs, then one by one by those of the game, in the same order: the two pictures have the
 * same pixels, 1 apart at most, but where a file repeats one texture in two ways at once. Each file has three copies on the screen,
 * each with its place, size, colors, light, skin and turn; one joins its parts where the file has some.
 *
 * Only in a build with the debug features, which can refuse the groups.
 */

enum GROUPS_STATE {
    GROUPS_RUNNING,
    GROUPS_ALIKE,
    GROUPS_DIFFERENT,
};

/**
 * Draws one file, in a paint of the screen layer.
 *
 * @param every  draws one of so many of the files of the archives
 * @param out    the folder of the pictures that differ
 * @return GROUPS_RUNNING until the last one
 */
GROUPS_STATE GroupsPaint(uint32_t every, const std::string& out);
