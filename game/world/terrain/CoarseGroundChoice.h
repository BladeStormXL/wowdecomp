#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <span>
#include <vector>
#include "engine/math/C3Vector.h"
#include "engine/models/DetailLevels.h"
#include "game/world/terrain/CoarseGround.h"

/**
 * Which squares of the coarse ground a view shows, and where it shows the full ground. It only counts: any thread may call it.
 *
 * A tile is drawn whole at the coarsest level when it is far enough for it, else each of its quarters is asked, down to the full ground. The
 * squares of a choice and those of the full ground cover the tile once.
 */
namespace CoarseGroundChoice {

/// The full ground is told in squares as wide as those of the finest coarse level: 2 x 2 chunks, a bit each, a row after the other from
/// the north west, the lowest bit first.
using FullSquares = uint64_t;

constexpr FullSquares NO_FULL_SQUARE = 0;
constexpr FullSquares ALL_FULL_SQUARES = ~FullSquares(0);

/// The bit of a square of the finest coarse level.
constexpr FullSquares FullSquareOf(const CoarseSquarePlace& place) {
    constexpr uint32_t SIDE = CoarseGround::CELLS_PER_SIDE / CoarseGround::FINEST_PER_SIDE;
    return FullSquares(1) << (place.row / SIDE * CoarseGround::FINEST_PER_SIDE + place.column / SIDE);
}

/// The squares a view did not take apart, for those of a tile: what keeps a level from going back and forth. All zero at first.
using Whole = std::bitset<CoarseGround::SQUARES>;

struct Choice {
    /// Numbers of CoarseGround::squares, without those that are all holes.
    std::array<uint8_t, CoarseGround::FINEST_PER_SIDE * CoarseGround::FINEST_PER_SIDE> squares = {};
    uint32_t count = 0;
    /// Where the full ground is to be drawn, and nowhere else.
    FullSquares full = NO_FULL_SQUARE;

    std::span<const uint8_t> Squares() const { return std::span(this->squares).first(this->count); }
};

/**
 * @param corner       the north west corner of the tile in the world; its height is not used
 * @param fullThere    where the full ground is loaded: elsewhere the finest coarse level stands in for it, however near
 * @param whole        what the same view kept of the tile, and keeps now; null for a view that keeps nothing
 */
Choice Choose(const DetailLevels::Values& values, const DetailLevels::View& view, const C3Vector& corner, const CoarseGround& ground, FullSquares fullThere, Whole* whole);

/// The north west corner of a tile of the map, by its number (row * 64 + column), at height 0.
C3Vector CornerOf(uint32_t tile);

/// From a place to the nearest one of a tile, whatever the heights.
float DistanceToTile(uint32_t tile, const C3Vector& eye);

/// The tiles within a distance, the nearest first.
void FindTiles(const C3Vector& eye, float reach, std::vector<uint32_t>& tiles);

} // namespace CoarseGroundChoice
