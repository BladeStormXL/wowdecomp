#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include "engine/math/C3Vector.h"
#include "game/world/buildings/BuildingData.h"

/**
 * The ground of a tile of a newer map as it is seen from far: the same tile at four levels of detail, from its own coarse file.
 *
 * It is for the drawing alone. What walks, swims or asks for a height has the full tile (TerrainTile): the heights here that no triangle
 * uses are not those of the ground.
 *
 * The places of a tile are its 129 x 129 corners, a row after the other, then the 128 x 128 middles of its cells. Row 0 is its north side
 * and rows go to the south, towards a smaller x of the world; column 0 is its west side and columns go to the east, towards a smaller y. A
 * cell is CELL yards on a side.
 */
struct CoarseGround {
    static constexpr uint32_t CELLS_PER_SIDE = 128;
    static constexpr uint32_t CORNERS_PER_SIDE = CELLS_PER_SIDE + 1;
    static constexpr uint32_t CORNERS = CORNERS_PER_SIDE * CORNERS_PER_SIDE;
    static constexpr uint32_t PLACES = CORNERS + CELLS_PER_SIDE * CELLS_PER_SIDE;
    static constexpr float TILE = 1600.0f / 3.0f;
    static constexpr float CELL = TILE / CELLS_PER_SIDE;
    /// How far a skirt hangs under the ground, in yards: as in the files.
    static constexpr float SKIRT_DEPTH = 32.0f;

    static constexpr uint32_t LEVELS = 4;
    /// 1 of the coarsest level, 4, 16, and 64 of the finest, which are as wide as two chunks.
    static constexpr uint32_t SQUARES = 1 + 4 + 16 + 64;
    static constexpr uint32_t FIRST_OF_FINEST = SQUARES - 64;
    static constexpr uint32_t FINEST_PER_SIDE = 8;

    /**
     * A part of the tile at one level. Number 0 is the whole tile at the coarsest, and the quarters of number n at the next finer level are
     * 4 n + 1 to 4 n + 4: north west, north east, south west, south east.
     *
     * Its triangles cover it but for the holes of the ground, and turn against the clock seen from above. Skirts follow them in the same
     * list: the sides of the ground along all four edges, seen from outside, for where it meets another level.
     */
    struct Square {
        uint32_t firstIndex = 0;
        /// Without those of the skirts, a multiple of three. 0 for one that is all holes.
        uint32_t indexCount = 0;
        uint32_t skirtIndexCount = 0;
        /// Of this square and of its quarters, without the skirts.
        float lowest = 0.0f;
        float highest = 0.0f;
    };

    /** A sheet of liquid. Its mesh is wider than the liquid: wetCells says where it is. */
    struct Liquid {
        /// The row of LiquidType and that of LiquidObject, as the full tile has them.
        uint16_t type = 0;
        uint16_t object = 0;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
        /// Added to its indices.
        uint32_t firstVertex = 0;
        uint32_t vertexCount = 0;
    };

    /// PLACES heights of the world, in yards.
    std::vector<float> heights;
    /// A number below PLACES is that place. A number from there on is the vertex of a skirt: it is SKIRT_DEPTH under the place that
    /// skirtPlaces has at number - PLACES.
    std::vector<uint16_t> indices;
    std::vector<uint16_t> skirtPlaces;
    std::array<Square, SQUARES> squares;

    std::vector<Liquid> liquids;
    std::vector<uint16_t> liquidIndices;
    /// Yards to the east and yards to the south of the north west corner of the tile, then the height of the world.
    std::vector<C3Vector> liquidVertices;
    /// Each has a value a cell, a row after the other, or is empty where the file has no such map: a byte that is more than 0 only where there is liquid, by all signs how deep it
    /// is, and a bit, the lowest of a byte first, where there is some.
    std::vector<uint8_t> liquidDepths;
    std::vector<uint8_t> wetCells;

    size_t MemorySize() const;
};

/** Where a square is on its tile, in cells. */
struct CoarseSquarePlace {
    uint8_t row = 0;
    uint8_t column = 0;
    uint8_t side = 0;
    /// Of DetailLevels::GroundLevel: 1 for the finest, 4 for the whole tile.
    uint8_t level = 0;
};

constexpr std::array<CoarseSquarePlace, CoarseGround::SQUARES> MakeCoarseSquarePlaces() {
    std::array<CoarseSquarePlace, CoarseGround::SQUARES> places = {};
    places[0] = { 0, 0, CoarseGround::CELLS_PER_SIDE, CoarseGround::LEVELS };

    for (uint32_t square = 1; square < CoarseGround::SQUARES; square++) {
        const CoarseSquarePlace& whole = places[(square - 1) / 4];
        const uint32_t quarter = (square - 1) % 4;
        const uint8_t side = whole.side / 2;
        places[square].row = static_cast<uint8_t>(whole.row + (quarter / 2) * side);
        places[square].column = static_cast<uint8_t>(whole.column + (quarter % 2) * side);
        places[square].side = side;
        places[square].level = static_cast<uint8_t>(whole.level - 1);
    }

    return places;
}

inline constexpr std::array<CoarseSquarePlace, CoarseGround::SQUARES> COARSE_SQUARE_PLACES = MakeCoarseSquarePlaces();

/**
 * Reads the coarse file of a tile, on any thread. It is read whole or refused whole, as the files of the full tile are (TerrainRead.h).
 *
 * @param report    why the file was refused; its unknown and unread chunks are set for a file that was read too
 * @return          null for a refused file
 */
std::unique_ptr<CoarseGround> ReadCoarseGround(Bytes file, ReadReport& report);
