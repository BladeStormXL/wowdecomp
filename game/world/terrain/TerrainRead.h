#pragma once

#include <memory>
#include "game/world/buildings/BuildingRead.h"
#include "game/world/terrain/TerrainData.h"

/**
 * The readers of the files of the ground: a tile, a map, the low detail of a map. They run on any thread and touch
 * nothing but their arguments.
 *
 * A file is read whole or refused whole: every count and every offset is checked against the sizes once, here, and
 * the spans of the result are then trusted. Chunks are found by their tag, in any order.
 */

/** What the reader of a tile needs to know of its map. */
struct TerrainMapFacts {
    /// The weights of the layers are a byte a place: see TerrainMap::F_BIG_WEIGHTS.
    bool bigWeights = false;

    TerrainMapFacts() = default;
    explicit TerrainMapFacts(const TerrainMap& map) : bigWeights(map.BigWeights()) {}
};

/** What a reader saw that is neither a fault nor in the structures; for the check tools. */
struct TerrainReadNotes {
    /// Chunks the header of the file places elsewhere than where their tag was found, or says are missing.
    uint32_t headerDisagrees = 0;
    uint32_t oldLiquids = 0;
    uint32_t liquids = 0;
    /// Liquids with heights that name no vertices of their own.
    uint32_t liquidsWithoutVertices = 0;
    /// Grounds that count baked shadows or sounds their bytes do not have.
    uint32_t promisedAndMissing = 0;
    /// Liquids that name a row of LiquidObject, and those of them whose bytes do not say what their vertices are.
    uint32_t liquidsByObject = 0;
    uint32_t liquidsOfUnknownKind = 0;
    /// Chunks with more layers than the drawing blends.
    uint32_t chunksOverDrawnLayers = 0;
    /// Placements that name their file neither by number nor by a text of the tile: no chunk may use them.
    uint32_t placementsWithoutFile = 0;
};

/** What the reader of the stock files does with a chunk of a tile, and with a chunk inside a chunk of its ground. */
ChunkUse TerrainTileChunkUse(uint32_t tag);
ChunkUse TerrainTileSubChunkUse(uint32_t tag);
ChunkUse TerrainMapChunkUse(uint32_t tag);
ChunkUse LowDetailTerrainChunkUse(uint32_t tag);

/**
 * Reads a tile of the ground.
 *
 * @param report    why the file was refused; its unknown chunks are set for a file that was read too
 * @return          null for a refused file
 */
std::unique_ptr<TerrainTile> ReadTerrainTile(Bytes file, const TerrainMapFacts& map, ReadReport& report, TerrainReadNotes* notes = nullptr);

/** The files of one tile of the newer kind. The far objects may be missing: they are then empty. */
struct TerrainTileFiles {
    Bytes root;
    Bytes textures;
    Bytes objects;
    Bytes farObjects;
};

/**
 * Reads a tile of the newer kind from its files: the ground, its textures, what is set on it, and what is seen of
 * it from far. It fills the same structure as the reader of the stock tiles. The reasons of a refusal start with
 * the file the fault is in.
 *
 * @return    null for a refused tile
 */
std::unique_ptr<TerrainTile> ReadModernTerrainTile(const TerrainTileFiles& files, const TerrainMapFacts& map, ReadReport& report, TerrainReadNotes* notes = nullptr);

/**
 * Whether the bytes are the ground of a tile of the newer kind, which needs its other files: such a file has none of
 * the lists a stock tile carries itself.
 */
bool IsModernTerrainRoot(Bytes file);

/** A tile with no ground: every cell of every chunk is a hole. What stands in for a tile that was refused. */
std::unique_ptr<TerrainTile> MakeEmptyTerrainTile();

/** Reads the file of a map. */
std::unique_ptr<TerrainMap> ReadTerrainMap(Bytes file, ReadReport& report);

/** Reads the low detail of a map. */
std::unique_ptr<LowDetailTerrain> ReadLowDetailTerrain(Bytes file, ReadReport& report);
