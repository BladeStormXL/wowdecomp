#pragma once

/**
 * The materials of real models, as our own programs draw with them, from the files of the game: which models share them, what a new
 * texture changes, the frames they may not be used in, those of the parts a model joins, and that a model gives them back.
 */

enum MATERIALS_STATE {
    MATERIALS_RUNNING,
    MATERIALS_RIGHT,
    MATERIALS_WRONG,
};

/**
 * Goes on for one frame, in a paint of the screen layer.
 *
 * @return MATERIALS_RUNNING until the last frame
 */
MATERIALS_STATE MaterialsPaint();
