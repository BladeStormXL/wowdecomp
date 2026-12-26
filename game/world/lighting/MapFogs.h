#pragma once

#include <vector>
#include "engine/graphics/device/modern-programs/ScreenFog.h"
#include "game/world/buildings/BuildingData.h"

/**
 * The bodies of fog of a newer map, which stand in the file <map>_fogs.wdt beside the list of its tiles. A map without the file, or with an
 * empty one, has none.
 */
namespace MapFogs {

/**
 * Reads a file of fogs: a chunk with a record for each body, and up to two more chunks for each, which name it by its number. A chunk that
 * names no body is left.
 *
 * @param report  the reason when the file was refused
 * @return the bodies with their places in the world; none for a file that was refused
 */
std::vector<ModernPrograms::FogBody> Read(Bytes file, ReadReport& report);

/// With the map: those of the one before are gone.
void Load(const char* mapPath, const char* mapName);
void Unload();

/// Those of the map that is loaded.
const std::vector<ModernPrograms::FogBody>& Bodies();
/// Changes with each map.
uint32_t Generation();

} // namespace MapFogs
