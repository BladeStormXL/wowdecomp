#ifndef ENGINE_SOURCE_GX_VULKAN_SHADERSETUP_H
#define ENGINE_SOURCE_GX_VULKAN_SHADERSETUP_H

namespace GxVk {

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

#endif
