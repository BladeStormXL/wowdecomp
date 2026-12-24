#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include "engine/graphics/device/shader-translator/Translator.h"
#include "engine/platform/ProgressWindow.h"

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
 * A player who cancels goes on to the game: the programs left are translated at their first draw.
 *
 * @param locale  the client's, "frFR" for the French texts
 * @return the window when there was one, to be closed once the game's window is there: without any window the system gives
 *         the front to another program, and the game opens behind it
 */
std::unique_ptr<ProgressWindow> PrepareShaders(const char* locale);

/**
 * Writes the pack again with the programs translated since it was written.
 */
void SaveShaders();

/**
 * SaveShaders, for the end of the client: once the device is gone and no extension asks for anything. PrepareShaders may be
 * called again after it.
 */
void CloseShaders();

// For the extensions: from any thread, before PrepareShaders too.

enum class ShadersAgain {
    /// The demand cannot be kept until the next start.
    No,
    ThisStart,
    NextStart,
};

/**
 * Asks for the pack to be made again from the archives: by PrepareShaders when it has not begun, else by the next start. The
 * pack in use does not change.
 */
ShadersAgain MakeShadersAgain();

struct ShadersHeld {
    /// The pack was found or made; else PrepareShaders is still to make it.
    bool ready = false;
    /// PrepareShaders made it.
    bool made = false;
    /// It is to be made again.
    bool again = false;
    /// The distinct programs, then their modules, those of refused programs included.
    uint32_t programs = 0;
    uint32_t modules = 0;
    uint32_t refused = 0;
    /// The modules the file does not hold yet.
    uint32_t added = 0;
    /// The size of the file.
    size_t bytes = 0;
};

ShadersHeld DescribeShaders();

/// The most bytes of code AddShaders takes for a program. The game's largest has a twentieth of it.
constexpr size_t SHADER_CODE_LIMIT = 0x10000;

enum class ShadersAdded {
    /// The pack holds them all.
    All,
    /// All but those that were refused.
    Some,
    /// Neither a program nor a whole .bls file; nothing was added.
    NotShaders,
    Stopped,
};

/**
 * Has the pack hold a program, or all those of a .bls file, translated now when it does not. On the calling thread.
 *
 * @param refused  called for each program that cannot be translated, with its permutation in the file; no lock is held
 * @param stop  asked before each program: true to leave the rest
 */
ShadersAdded AddShaders(const uint8_t* bytes, size_t size, const std::function<void(uint32_t permutation, const char* why)>& refused, const std::function<bool()>& stop);

} // namespace GxVk
