#pragma once

#include <string>

/**
 * The loading of the files of models as the client does it, without drawing them: many files asked for at once, how long
 * that takes the main thread and in all, and what became of each; then the cases of the life of one file, and copies of
 * files with bytes missing or changed, written to the run folder.
 */

enum MODEL_LOADS_STATE {
    MODEL_LOADS_RUNNING,
    MODEL_LOADS_RIGHT,
    MODEL_LOADS_WRONG,
};

/**
 * Does it all in one paint of the screen layer.
 *
 * @param list    a file with the names of the models, the last word of each line; or a number, for each n-th model of
 *                the archives
 * @param end     only asks for the files, and leaves with all of them on their way
 */
MODEL_LOADS_STATE ModelLoadsPaint(const std::string& list, bool end);
