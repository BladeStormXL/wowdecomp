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
 * Translates, before the game starts, every program of every file of the newer client the player has: those of
 * Shaders\Vertex\dx_6_0 and Shaders\Pixel\dx_6_0, loose in the folder of the game, in a folder opened as an archive or in
 * an archive. With the archives open and before the device. Without any such file it does nothing and says nothing.
 *
 * The names come from the folders and from the lists of names of the archives. The list of an archive is read once: the
 * pack keeps which of its files are programs, until the archive changes. An archive without a list is looked into for the
 * names the other places gave.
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
