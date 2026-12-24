#pragma once

#include "engine/graphics/device/shader-translator/Translator.h"

namespace GxVk {

/**
 * Tells whether a vertex program can draw a model: it reads bones from c31 through a0, or one bone there by number. Those that
 * have something else in these registers read more of them by number.
 *
 * @param translation  the program's, without any option
 */
bool ReadsBones(const Translation& translation);

/**
 * Opens the pack of translated shaders; when there is none that can be used, makes it from the .bls files of the open
 * archives, behind a window that shows the progress. To be called once, with the archives open and before the device.
 *
 * A player who closes the window goes on to the game: the programs left are translated at their first draw.
 *
 * @param locale  the client's, "frFR" for the French texts
 */
void PrepareShaders(const char* locale);

/**
 * Writes the pack again with the programs translated during the session. To be called once the device is gone.
 */
void SaveShaders();

} // namespace GxVk
