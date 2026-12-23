#ifndef GAME_WORLD_BUILDINGS_BUILDINGREAD_H
#define GAME_WORLD_BUILDINGS_BUILDINGREAD_H

#include <memory>
#include "game/world/buildings/BuildingData.h"

/**
 * The readers of the buildings' files. They run on any thread and touch nothing but their arguments.
 *
 * A file is read whole or refused whole: every count and every offset is checked against the sizes once, here, and
 * the spans of the result are then trusted. Chunks are found by their tag, in any order.
 */

/** What a group's reader needs to know of its root, copied so that the root may change meanwhile. */
struct BuildingRootFacts {
    uint32_t flags = 0;
    uint32_t materialCount = 0;
    uint32_t portalRefCount = 0;
    uint32_t lightCount = 0;
    uint32_t doodadCount = 0;
    uint32_t fogCount = 0;
    /// Where the names the groups give for themselves are in the root's names, with their closing zero.
    uint32_t groupNamesBase = 0;
    uint32_t groupNamesSize = 0;

    BuildingRootFacts() = default;
    explicit BuildingRootFacts(const BuildingRoot& root);
};

/** What a chunk of a file is to the client. */
enum class ChunkUse : uint8_t {
    /// Its content is in the structures.
    Held,
    /// Known, and left out on purpose.
    NotNeeded,
    /// No reader knows the tag.
    Unknown,
};

ChunkUse BuildingRootChunkUse(uint32_t tag);
ChunkUse BuildingGroupChunkUse(uint32_t tag);

/**
 * Reads the root file of a building in the stock format.
 *
 * @param report    why the file was refused; its unknown chunk is set for a file that was read too
 * @return          null for a refused file
 */
std::unique_ptr<BuildingRoot> ReadBuildingRoot(Bytes file, ReadReport& report);

/** Reads a group file of a building in the stock format. */
std::unique_ptr<BuildingGroup> ReadBuildingGroup(Bytes file, const BuildingRootFacts& root, ReadReport& report);

#endif
