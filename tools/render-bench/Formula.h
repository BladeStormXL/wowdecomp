#pragma once

#include <cstdint>
#include <string>

/**
 * The first program of our own beside the program of the game it stands for: the same objects are drawn with both, and the two
 * pictures are compared, then both are timed. The game's program comes from its archives.
 *
 * The surfaces of the newer buildings too. Some have no program in the game: those are compared with what the processor computes
 * (BuildingReference.h).
 *
 * To be run with several samples a pixel too (-cvar gxMultisample=4): only then does it show what a pixel reads on the edge of a
 * triangle.
 */

enum FORMULA_STATE {
    FORMULA_RUNNING,
    FORMULA_ALIKE,
    /// A picture is further from the game's than it may be, or could not be made.
    FORMULA_DIFFERENT,
};

/**
 * Draws one frame, in a paint of the screen layer.
 *
 * @param draws  objects of the timed scene of many small ones
 * @param folder  where the two pictures of a case go when they are too different
 * @return FORMULA_RUNNING until the last frame
 */
FORMULA_STATE FormulaPaint(uint32_t draws, const std::string& folder);
