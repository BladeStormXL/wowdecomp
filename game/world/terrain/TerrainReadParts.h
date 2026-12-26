#pragma once

#include <algorithm>
#include <vector>
#include "game/world/buildings/BuildingReadParts.h"
#include "game/world/terrain/TerrainRead.h"

/**
 * What the reader of the stock tiles and the reader of the newer ones share: the sizes of the records both have, the
 * checks of the weights and of the liquids, and the places a first pass over a tile keeps.
 */
namespace TerrainReadParts {

using namespace BuildingReadParts;

constexpr uint32_t TERRAIN_FILE_VERSION = 18;

constexpr uint32_t MVER = ChunkTag("MVER");
constexpr uint32_t MHDR = ChunkTag("MHDR");
constexpr uint32_t MCIN = ChunkTag("MCIN");
constexpr uint32_t MTEX = ChunkTag("MTEX");
constexpr uint32_t MMDX = ChunkTag("MMDX");
constexpr uint32_t MMID = ChunkTag("MMID");
constexpr uint32_t MWMO = ChunkTag("MWMO");
constexpr uint32_t MWID = ChunkTag("MWID");
constexpr uint32_t MDDF = ChunkTag("MDDF");
constexpr uint32_t MODF = ChunkTag("MODF");
constexpr uint32_t MH2O = ChunkTag("MH2O");
constexpr uint32_t MCNK = ChunkTag("MCNK");
constexpr uint32_t MFBO = ChunkTag("MFBO");
constexpr uint32_t MTXF = ChunkTag("MTXF");
constexpr uint32_t MCVT = ChunkTag("MCVT");
constexpr uint32_t MCNR = ChunkTag("MCNR");
constexpr uint32_t MCLY = ChunkTag("MCLY");
constexpr uint32_t MCRF = ChunkTag("MCRF");
constexpr uint32_t MCSH = ChunkTag("MCSH");
constexpr uint32_t MCAL = ChunkTag("MCAL");
constexpr uint32_t MCLQ = ChunkTag("MCLQ");
constexpr uint32_t MCSE = ChunkTag("MCSE");
constexpr uint32_t MCCV = ChunkTag("MCCV");
constexpr uint32_t MPHD = ChunkTag("MPHD");
constexpr uint32_t MAIN = ChunkTag("MAIN");
constexpr uint32_t MAOF = ChunkTag("MAOF");
constexpr uint32_t MARE = ChunkTag("MARE");
constexpr uint32_t MAHO = ChunkTag("MAHO");
constexpr uint32_t MAID = ChunkTag("MAID");
constexpr uint32_t MANM = ChunkTag("MANM");
constexpr uint32_t MAOE = ChunkTag("MAOE");
constexpr uint32_t MLDD = ChunkTag("MLDD");
constexpr uint32_t MLDX = ChunkTag("MLDX");
constexpr uint32_t MLMD = ChunkTag("MLMD");
constexpr uint32_t MLMX = ChunkTag("MLMX");
constexpr uint32_t MLMB = ChunkTag("MLMB");

constexpr size_t CHUNK_HEADER_SIZE = 8;
constexpr size_t TILE_HEADER_SIZE = 64;
constexpr size_t GROUND_HEADER_SIZE = 128;
constexpr size_t LAYER_SIZE = 16;
constexpr size_t PLACED_DOODAD_SIZE = 36;
constexpr size_t PLACED_BUILDING_SIZE = 64;
constexpr uint16_t PLACED_BUILDING_SCALED = 0x4;
constexpr uint16_t PLACED_BUILDING_BY_NUMBER = 0x8;
/// The eight numbers a map has for each of its tiles.
constexpr size_t MAP_TILE_FILES_SIZE = 32;
constexpr size_t NORMALS_SIZE = TERRAIN_HEIGHTS_PER_CHUNK * 3;
/// What a file says the normals take: thirteen bytes more than they do, which the size written in most files leaves out.
constexpr size_t NORMALS_SIZE_IN_FILE = 448;
constexpr size_t LIQUID_CHUNK_SIZE = 12;
constexpr size_t LIQUID_INSTANCE_SIZE = 24;
constexpr uint32_t OLD_LIQUID_KINDS = 4;
constexpr uint32_t OLD_LIQUID_FIRST_FLAG = 0x4;
constexpr uint32_t OLD_LIQUID_VERTICES = 9 * 9;
constexpr uint32_t OLD_LIQUID_CELLS = 8 * 8;
/// The levels, the vertices and the cells of an old liquid; two flows follow, which nothing reads.
constexpr size_t OLD_LIQUID_READ_SIZE = 8 + OLD_LIQUID_VERTICES * 8 + OLD_LIQUID_CELLS;
constexpr size_t OLD_LIQUID_SIZE = OLD_LIQUID_READ_SIZE + 4 + 2 * 40;
constexpr uint32_t LOW_DETAIL_BUILDING_SIZE = 64;
/// From this number on, the second word of a liquid of a newer tile is its row of LiquidObject and not the kind of
/// its vertices.
constexpr uint16_t FIRST_LIQUID_OBJECT = 42;

static_assert(sizeof(TerrainSoundEmitter) == 28 && sizeof(TerrainLayer) == 16);

/** The chunk of each tag a file has once; a tag met again replaces the one before. */
struct Found {
    Bytes bytes;
    bool there = false;
    /// Where its eight bytes of tag and size start in the file.
    size_t at = 0;

    void Set(Bytes chunk, const std::byte* fileStart) {
        this->bytes = chunk;
        this->there = true;
        this->at = static_cast<size_t>(chunk.data() - fileStart) - CHUNK_HEADER_SIZE;
    }
};

/** What the first pass keeps of a chunk of ground. */
struct GroundParts {
    Bytes header;
    Bytes heights;
    Bytes normals;
    Bytes layers;
    Bytes refs;
    Bytes shadows;
    Bytes weights;
    Bytes oldLiquids;
    Bytes emitters;
    Bytes colors;
    bool hasShadows = false;
    bool hasColors = false;
    bool hasWeights = false;
    bool hasOldLiquids = false;
    bool there = false;
    uint32_t layerCount = 0;
    uint32_t doodadCount = 0;
    uint32_t buildingCount = 0;
    uint32_t emitterCount = 0;
    uint32_t oldLiquidCount = 0;
    uint32_t liquidCount = 0;
    /// Where its liquids of the newer kind start in the tile's chunk of liquids.
    size_t liquidsAt = 0;
};

/** The rectangle and the lists of one liquid of the newer kind, checked against its chunk. */
struct LiquidParts {
    TerrainLiquid liquid;
    size_t heightsAt = 0;
    size_t depthsAt = 0;
    size_t coordsAt = 0;
    bool hasHeights = false;
    bool hasDepths = false;
    bool hasCoords = false;
};

/// Far above what ground has: two liquids in a chunk at most in the files of the game.
constexpr uint32_t MAX_LIQUIDS_PER_CHUNK = 32;

/** How many bytes of all three kinds the liquids of a tile take. */
struct LiquidSizes {
    size_t floats = 0;
    size_t bytes = 0;
    size_t words = 0;
};

/** The holes of a stock chunk, a bit for two cells by two, as a bit a cell. */
inline TerrainHoles WidenHoles(uint16_t holes) {
    TerrainHoles wide = TERRAIN_NO_HOLE;

    for (uint32_t row = 0; row < TERRAIN_CELLS_PER_SIDE; row++) {
        for (uint32_t column = 0; column < TERRAIN_CELLS_PER_SIDE; column++) {
            if ((holes >> (4 * (row >> 1) + (column >> 1))) & 1) {
                wide |= TerrainHoles(1) << (row * TERRAIN_CELLS_PER_SIDE + column);
            }
        }
    }

    return wide;
}

/// A name of a file is copied into buffers of the length of a path, with room left for what is added to it.
constexpr size_t MAX_NAME_LENGTH = 240;

/** Whether a text has a closing zero at or after a place, near enough for the name of a file. */
inline bool EndsAfter(Bytes text, size_t at) {
    for (size_t i = at; i < text.size() && i - at <= MAX_NAME_LENGTH; i++) {
        if (text[i] == std::byte(0)) {
            return true;
        }
    }

    return false;
}

/**
 * Why the weights of a layer are not all there, null when they are, from a place of the chunk's weights on, for a square of the given
 * side: a row of half bytes or of bytes after the other, or runs, of which the last of a row may go past its end.
 */
inline const char* WeightsFault(Bytes weights, size_t at, uint32_t side, bool big, bool packed) {
    static const char* const SHORT = "the weights of a layer end before their square";

    if (at > weights.size()) {
        return SHORT;
    }

    const size_t left = weights.size() - at;

    if (!big) {
        return left >= static_cast<size_t>(side) * (side >> 1) ? nullptr : SHORT;
    }

    if (!packed) {
        return left >= static_cast<size_t>(side) * side ? nullptr : SHORT;
    }

    size_t in = at;

    for (uint32_t row = 0; row < side; row++) {
        uint32_t out = 0;

        while (out < side) {
            if (in >= weights.size()) {
                return SHORT;
            }

            const uint8_t head = static_cast<uint8_t>(weights[in++]);
            const uint32_t run = head & 0x7F;

            // A run of one value takes one byte more, a run of values as many as it is long.
            const size_t taken = (head & 0x80) ? 1 : run;

            if (taken > weights.size() - in) {
                return SHORT;
            }

            // A run longer than what is left of its row is accepted: the drawing cuts it at the end of the row.
            in += taken;
            out += run;
        }
    }

    return nullptr;
}

/**
 * Walks the chunks inside a chunk of ground. The sizes three of them have in the files are not what they take: the
 * header of the ground says it for the weights and for the old liquids, and the normals always take the same.
 *
 * @return    false for a chunk that goes on past the end
 */
template <class Visit>
bool WalkGround(Bytes body, uint32_t weightsSize, uint32_t oldLiquidsSize, Visit&& visit) {
    while (body.size() >= CHUNK_HEADER_SIZE) {
        const uint32_t tag = Load<uint32_t>(body, 0);
        size_t size = Load<uint32_t>(body, 4);
        body = body.subspan(CHUNK_HEADER_SIZE);

        if (tag == MCNR) {
            // The thirteen bytes after the normals are left out of the size by the files of this version.
            size = NORMALS_SIZE_IN_FILE <= body.size() ? NORMALS_SIZE_IN_FILE : NORMALS_SIZE;
        } else if (tag == MCAL) {
            if (weightsSize < CHUNK_HEADER_SIZE) {
                return false;
            }

            size = weightsSize - CHUNK_HEADER_SIZE;
        } else if (tag == MCLQ && oldLiquidsSize > CHUNK_HEADER_SIZE) {
            size = oldLiquidsSize - CHUNK_HEADER_SIZE;
        }

        if (size > body.size()) {
            return false;
        }

        visit(tag, body.first(size));
        body = body.subspan(size);
    }

    return true;
}

/**
 * Reads the liquids of the newer kind of one chunk of ground from the tile's chunk of liquids.
 *
 * @return    null when they fit, else why they do not
 */
inline const char* MeasureLiquids(Bytes liquids, uint32_t chunk, std::vector<LiquidParts>& out, LiquidSizes& sizes, TerrainReadNotes* notes, const std::vector<uint32_t>* dataPlaces = nullptr) {
    const size_t entry = static_cast<size_t>(chunk) * LIQUID_CHUNK_SIZE;
    const uint32_t instancesAt = Load<uint32_t>(liquids, entry);
    const uint32_t count = Load<uint32_t>(liquids, entry + 4);

    if (!count) {
        return nullptr;
    }

    if (instancesAt > liquids.size() || count > (liquids.size() - instancesAt) / LIQUID_INSTANCE_SIZE) {
        return "liquids past the end of their chunk";
    }

    // Every chunk may name the same liquids: without a limit, a small file would ask for a great deal of memory.
    if (count > MAX_LIQUIDS_PER_CHUNK) {
        return "more liquids in a chunk than any ground has";
    }

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = instancesAt + static_cast<size_t>(i) * LIQUID_INSTANCE_SIZE;
        LiquidParts parts;
        TerrainLiquid& liquid = parts.liquid;
        const uint16_t kind = Load<uint16_t>(liquids, at + 2);
        const bool byObject = dataPlaces && kind >= FIRST_LIQUID_OBJECT;
        liquid.type = Load<uint16_t>(liquids, at);
        liquid.vertexKind = static_cast<uint8_t>(kind < 0xFF ? kind : 0xFF);
        liquid.object = byObject ? kind : 0;
        liquid.minLevel = Load<float>(liquids, at + 4);
        liquid.maxLevel = Load<float>(liquids, at + 8);
        liquid.x = Load<uint8_t>(liquids, at + 12);
        liquid.y = Load<uint8_t>(liquids, at + 13);
        liquid.width = Load<uint8_t>(liquids, at + 14);
        liquid.height = Load<uint8_t>(liquids, at + 15);
        const uint32_t cellsAt = Load<uint32_t>(liquids, at + 16);
        const uint32_t verticesAt = Load<uint32_t>(liquids, at + 20);

        if (liquid.x + liquid.width > TERRAIN_CELLS_PER_SIDE || liquid.y + liquid.height > TERRAIN_CELLS_PER_SIDE) {
            return "a liquid wider than its chunk";
        }

        liquid.cells = ~uint64_t(0);

        if (cellsAt) {
            const size_t cellBytes = (static_cast<size_t>(liquid.width) * liquid.height + 7) / 8;

            if (cellsAt > liquids.size() || cellBytes > liquids.size() - cellsAt) {
                return "the cells of a liquid past the end of their chunk";
            }

            liquid.cells = 0;
            memcpy(&liquid.cells, liquids.data() + cellsAt, cellBytes);
        }

        const size_t vertices = liquid.VertexCount();
        size_t needed = 0;

        if (byObject) {
            // The tables say what the vertices of such a liquid are. The file says it too: its vertices end where
            // the next thing of the chunk starts, and each kind takes another number of bytes a vertex.
            liquid.vertexKind = TerrainLiquid::KIND_UNKNOWN;

            if (!verticesAt) {
                // Flat at the height its instance gives, below. That of a sea is 0.
                liquid.vertexKind = TerrainLiquid::KIND_HEIGHT_DEPTH;
            } else if (verticesAt < liquids.size()) {
                const auto next = std::upper_bound(dataPlaces->begin(), dataPlaces->end(), verticesAt);
                const size_t end = next == dataPlaces->end() ? liquids.size() : *next;
                const size_t taken = end - verticesAt;

                if (taken == vertices * 5) {
                    liquid.vertexKind = TerrainLiquid::KIND_HEIGHT_DEPTH;
                } else if (taken == vertices * 8) {
                    liquid.vertexKind = TerrainLiquid::KIND_HEIGHT_COORDS;
                } else if (taken == vertices) {
                    liquid.vertexKind = TerrainLiquid::KIND_DEPTH;
                } else if (taken == vertices * 9) {
                    liquid.vertexKind = TerrainLiquid::KIND_HEIGHT_COORDS_DEPTH;
                }
            }

            if (notes) {
                notes->liquidsByObject++;
                notes->liquidsOfUnknownKind += liquid.vertexKind == TerrainLiquid::KIND_UNKNOWN;
            }
        }

        // A liquid of a newer tile whose kind has heights, and that has no vertices of its own, is flat at the
        // height its instance gives. In a tile in one file such a liquid has always taken its heights from the start
        // of the chunk.
        liquid.flat = dataPlaces && !verticesAt
            && (liquid.vertexKind == TerrainLiquid::KIND_HEIGHT_DEPTH || liquid.vertexKind == TerrainLiquid::KIND_HEIGHT_COORDS || liquid.vertexKind == TerrainLiquid::KIND_HEIGHT_COORDS_DEPTH);

        switch (liquid.flat ? TerrainLiquid::KIND_UNKNOWN : liquid.vertexKind) {
            case TerrainLiquid::KIND_HEIGHT_DEPTH:
                parts.hasHeights = true;
                parts.hasDepths = true;
                parts.heightsAt = verticesAt;
                parts.depthsAt = verticesAt + vertices * sizeof(float);
                needed = vertices * (sizeof(float) + 1);
                break;

            case TerrainLiquid::KIND_HEIGHT_COORDS:
                parts.hasHeights = true;
                parts.hasCoords = true;
                parts.heightsAt = verticesAt;
                parts.coordsAt = verticesAt + vertices * sizeof(float);
                needed = vertices * (sizeof(float) + 2 * sizeof(uint16_t));
                break;

            case TerrainLiquid::KIND_DEPTH:
                parts.hasDepths = verticesAt != 0;
                parts.depthsAt = verticesAt;
                needed = parts.hasDepths ? vertices : 0;
                break;

            case TerrainLiquid::KIND_HEIGHT_COORDS_DEPTH:
                // Only a liquid whose kind its own bytes gave is of this one: the stock reader holds nothing of it.
                if (byObject) {
                    parts.hasHeights = true;
                    parts.hasCoords = true;
                    parts.hasDepths = true;
                    parts.heightsAt = verticesAt;
                    parts.coordsAt = verticesAt + vertices * sizeof(float);
                    parts.depthsAt = parts.coordsAt + vertices * 2 * sizeof(uint16_t);
                    needed = vertices * (sizeof(float) + 2 * sizeof(uint16_t) + 1);
                }

                break;

            default:
                break;
        }

        if (verticesAt > liquids.size() || needed > liquids.size() - verticesAt) {
            return "the vertices of a liquid past the end of their chunk";
        }

        sizes.floats += parts.hasHeights ? vertices : 0;
        sizes.bytes += parts.hasDepths ? vertices : 0;
        sizes.words += parts.hasCoords ? vertices * 2 : 0;

        if (notes) {
            notes->liquids++;
            notes->liquidsWithoutVertices += parts.hasHeights && !verticesAt;
        }

        out.push_back(parts);
    }

    return nullptr;
}

template <class T>
size_t AddList(Layout& layout, size_t count) {
    return layout.Add<T>(count);
}

} // namespace TerrainReadParts
