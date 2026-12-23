#ifndef TOOLS_RENDERBENCH_STARTUP_H
#define TOOLS_RENDERBENCH_STARTUP_H

/**
 * What the engine and the world need before they run, as the client's own start-up (WoW/Source/Client.cpp) without the
 * login, the interface and the network.
 */

/**
 * Finds the locale and opens the archives, in the client's order.
 *
 * @param basePath    the folder that holds Data, with a trailing backslash; it is only read
 * @return            false with a required archive missing
 */
bool StartupOpenData(const char* basePath);
void StartupCloseData();

/** The textures, the models and the screen, once the device exists, in the interactive event context. */
void StartupInitializeServices();
void StartupDestroyServices();

#endif
