#pragma once

#include <functional>
#include <memory>
#include "engine/graphics/device/vulkan/ProgramSetup.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"

namespace GxVk {

/// The pack of the client, where the start keeps the translations of the player's newer programs (ProgramSetup.h).
std::shared_ptr<ProgramPack> GetPlayerProgramPack();

/// Where the thread of TranslatedPrograms keeps what it translates while the game is played.
extern const char* const PLAYER_PROGRAM_FOLDER;

/**
 * Translates, before the game starts, every program of every file of the newer client the player has: those of the folders
 * dx_6_0 of Shaders\Vertex, Shaders\Pixel, Shaders\Compute and Shaders\Geometry, loose in the folder of the game, in a
 * folder opened as an archive or in an archive. With the archives open and before the device. Without any such file it
 * translates nothing and says nothing; the pack then holds only what it learnt of the archives.
 *
 * The names come from the folders, from the lists of names of the archives, and from the library: an archive is asked for
 * each file the library knows, so that one without a list, or with a list that lacks names, gives them all the same. An
 * archive is asked once: the pack keeps which of its files are programs, until the archive changes. A file the library does
 * not know, alone in an archive that does not list it, is not found.
 *
 * @param cancelled  asked between programs; true leaves the rest for the next start
 * @param show  called while there is work, from any thread, one call at a time
 */
ProgramSetup::Result PreparePlayerPrograms(const std::function<bool()>& cancelled, const std::function<void(const ProgramSetup::Progress&)>& show);


/// Leaves the file of the pack, for the end of the client.
void ClosePlayerPrograms();

/// Says in the log of the device where the programs of a session came from: how many the start had ready, and how many
/// were translated while the game was played.
void LogPlayerPrograms(const TranslatedPrograms::Counts& counts);

} // namespace GxVk
