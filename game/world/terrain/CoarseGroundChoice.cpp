#include "game/world/terrain/CoarseGroundChoice.h"
#include <algorithm>
#include <cmath>

namespace CoarseGroundChoice {

namespace {

constexpr uint32_t TILES_PER_SIDE = 64;
constexpr float HALF_MAP = CoarseGround::TILE * (TILES_PER_SIDE / 2);

/// From a number to the nearest one from low to high.
float Beyond(float value, float low, float high) {
    return std::max({ low - value, value - high, 0.0f });
}

struct Chooser {
    const DetailLevels::Values& values;
    const DetailLevels::View& view;
    const C3Vector& corner;
    const CoarseGround& ground;
    FullSquares fullThere;
    Whole before;
    Whole now;
    Choice choice;

    float DistanceTo(uint32_t number) const {
        const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[number];
        const CoarseGround::Square& square = this->ground.squares[number];
        const float north = this->corner.x - static_cast<float>(place.row) * CoarseGround::CELL;
        const float west = this->corner.y - static_cast<float>(place.column) * CoarseGround::CELL;
        const float side = static_cast<float>(place.side) * CoarseGround::CELL;
        const C3Vector& eye = this->view.eye;
        const float x = Beyond(eye.x, north - side, north);
        const float y = Beyond(eye.y, west - side, west);
        const float z = Beyond(eye.z, square.lowest, square.highest);
        return std::sqrt(x * x + y * y + z * z);
    }

    void Draw(uint32_t number) {
        if (this->ground.squares[number].indexCount) {
            this->choice.squares[this->choice.count++] = static_cast<uint8_t>(number);
        }
    }

    /// @param wasWhole  a square around this one was not taken apart the last time
    void Visit(uint32_t number, bool wasWhole) {
        const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[number];
        wasWhole = wasWhole || this->before[number];

        if (DetailLevels::GroundLevel(this->values, this->view, this->DistanceTo(number), wasWhole ? place.level : 0) >= place.level) {
            this->now[number] = true;
            this->Draw(number);
            return;
        }

        if (number < CoarseGround::FIRST_OF_FINEST) {
            for (uint32_t quarter = 1; quarter <= 4; quarter++) {
                this->Visit(number * 4 + quarter, wasWhole);
            }

            return;
        }

        const FullSquares square = FullSquareOf(place);

        if (this->fullThere & square) {
            this->choice.full |= square;
        } else {
            this->Draw(number);
        }
    }
};

} // namespace

Choice Choose(const DetailLevels::Values& values, const DetailLevels::View& view, const C3Vector& corner, const CoarseGround& ground, FullSquares fullThere, Whole* whole) {
    Chooser chooser{ .values = values, .view = view, .corner = corner, .ground = ground, .fullThere = fullThere, .before = whole ? *whole : Whole(), .now = {}, .choice = {} };
    chooser.Visit(0, false);

    if (whole) {
        *whole = chooser.now;
    }

    return chooser.choice;
}

C3Vector CornerOf(uint32_t tile) {
    return C3Vector(HALF_MAP - static_cast<float>(tile / TILES_PER_SIDE) * CoarseGround::TILE, HALF_MAP - static_cast<float>(tile % TILES_PER_SIDE) * CoarseGround::TILE, 0.0f);
}

float DistanceToTile(uint32_t tile, const C3Vector& eye) {
    const C3Vector corner = CornerOf(tile);
    const float x = Beyond(eye.x, corner.x - CoarseGround::TILE, corner.x);
    const float y = Beyond(eye.y, corner.y - CoarseGround::TILE, corner.y);
    return std::sqrt(x * x + y * y);
}

void FindTiles(const C3Vector& eye, float reach, std::vector<uint32_t>& tiles) {
    tiles.clear();

    if (!std::isfinite(eye.x) || !std::isfinite(eye.y) || !(reach >= 0.0f)) {
        return;
    }

    const auto clamp = [](float place) { return static_cast<uint32_t>(std::clamp(std::floor(place / CoarseGround::TILE), 0.0f, static_cast<float>(TILES_PER_SIDE - 1))); };
    const uint32_t firstRow = clamp(HALF_MAP - eye.x - reach);
    const uint32_t lastRow = clamp(HALF_MAP - eye.x + reach);
    const uint32_t firstColumn = clamp(HALF_MAP - eye.y - reach);
    const uint32_t lastColumn = clamp(HALF_MAP - eye.y + reach);

    for (uint32_t row = firstRow; row <= lastRow; row++) {
        for (uint32_t column = firstColumn; column <= lastColumn; column++) {
            const uint32_t tile = row * TILES_PER_SIDE + column;

            if (DistanceToTile(tile, eye) <= reach) {
                tiles.push_back(tile);
            }
        }
    }

    std::ranges::sort(tiles, {}, [&](uint32_t tile) { return DistanceToTile(tile, eye); });
}

} // namespace CoarseGroundChoice
