#pragma once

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
    CImVector ambientColor;
    uint32_t materialCount = 0;
    uint32_t portalRefCount = 0;
    uint32_t lightCount = 0;
    uint32_t doodadCount = 0;
    uint32_t fogCount = 0;
    /// Where the names the groups give for themselves are in the root's names, with their closing zero.
    uint32_t groupNamesBase = 0;
    uint32_t groupNamesSize = 0;
    /// The root is of the newer kind: its groups are too.
    bool filesByNumber = false;
    uint32_t groupCount = 0;
    uint32_t newLightCount = 0;

    BuildingRootFacts() = default;
    explicit BuildingRootFacts(const BuildingRoot& root);
};

/** What a chunk of a file is to the client. */
enum class ChunkUse : uint8_t {
    /// Its content is in the structures.
    Held,
    /// Known, and left out on purpose.
    NotNeeded,
    /// Known, and no reader keeps it yet: a file that has one with something in it says so in its report.
    NotReadYet,
    /// No reader knows the tag.
    Unknown,
};

/** What the reader of the stock files does with a chunk. */
ChunkUse BuildingRootChunkUse(uint32_t tag);
ChunkUse BuildingGroupChunkUse(uint32_t tag);

/**
 * Reads the root file of a building, stock or newer: the file says which. A stock root has the names of its textures
 * in it; a newer one names every file by number.
 *
 * @param report    why the file was refused; its unknown and unread chunks are set for a file that was read too
 * @return          null for a refused file
 */
std::unique_ptr<BuildingRoot> ReadBuildingRoot(Bytes file, ReadReport& report);

/**
 * Reads a group file of a building, of the kind its root is.
 *
 * @param level    0 for the group itself, 1 and more for its file of a lower level of detail, which has no face
 *                 facts and no tree
 */
std::unique_ptr<BuildingGroup> ReadBuildingGroup(Bytes file, const BuildingRootFacts& root, ReadReport& report, uint8_t level = 0);

/** The name of the file of a group that its root does not name by number: "name_012.wmo", "name_012_lod1.wmo". */
void BuildingGroupFileName(const char* rootName, uint32_t group, uint32_t level, char* out, size_t outSize);
