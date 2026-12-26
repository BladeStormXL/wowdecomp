#include "game/world/terrain/GroundPlants.h"

#include <algorithm>
#include <cmath>
#include "engine/math/crandom.h"

namespace {

using ModernPrograms::GRASS_CELL_SIDE;
using ModernPrograms::GRASS_FULL_DENSITY;

/// The places of the table that shares the plants of an effect between its doodads, and how far apart a doodad's are.
constexpr uint32_t SHARES = 100;
constexpr uint32_t SHARE_WALK = 37;
constexpr uint8_t NO_DOODAD = 0xFF;

using Shares = std::array<uint8_t, SHARES>;

/// Which doodad of an effect each place has: each takes its share of them, spread evenly.
Shares ShareDoodads(const GroundCover::Effect& effect) {
    Shares shares;
    shares.fill(NO_DOODAD);

    std::array<float, GroundCover::DOODADS> weights;
    float whole = 0.0f;

    for (uint32_t i = 0; i < GroundCover::DOODADS; i++) {
        weights[i] = std::isfinite(effect.weights[i]) && effect.weights[i] > 0.0f ? effect.weights[i] : 0.0f;
        whole += weights[i];
    }

    if (!(whole > 0.0f) || !std::isfinite(whole)) {
        return shares;
    }

    float sum = 0.0f;
    uint32_t slot = 0;
    uint32_t done = 0;

    for (uint32_t i = 0; i < GroundCover::DOODADS; i++) {
        sum += weights[i];
        const uint32_t upTo = std::min(static_cast<uint32_t>(std::lround(sum * static_cast<float>(SHARES) / whole)), SHARES);

        for (; done < upTo; done++) {
            shares[slot % SHARES] = static_cast<uint8_t>(i);
            slot += SHARE_WALK;
        }
    }

    return shares;
}

} // namespace

void SetGroundPlants(const ModernPrograms::GrassChunk& chunk, const GroundCover& cover, uint32_t density, std::vector<ModernPrograms::GrassPlant>& plants, uint32_t upTo) {
    constexpr float HALF = GRASS_CELL_SIDE / 2.0f;
    constexpr float STEEPEST = 0.4f;
    constexpr float HALF_TURN = 3.14159265f;

    plants.clear();
    density = std::min(density, GRASS_FULL_DENSITY);

    std::array<Shares, GroundCover::LAYERS> shares;

    for (uint32_t layer = 0; layer < GroundCover::LAYERS; layer++) {
        if (cover.effects[layer]) {
            shares[layer] = ShareDoodads(*cover.effects[layer]);
        }
    }

    CRndSeed seed(chunk.column | chunk.row << 16);

    // All the cells are drawn first, then the plants of each.
    std::array<std::array<uint8_t, 2>, GRASS_FULL_DENSITY> cells;

    for (uint32_t draw = 0; draw < density; draw++) {
        cells[draw][0] = static_cast<uint8_t>(CRandom::uint32_(seed) & 7);
        cells[draw][1] = static_cast<uint8_t>(CRandom::uint32_(seed) & 7);
    }

    for (uint32_t draw = 0; draw < std::min(density, upTo); draw++) {
        const uint8_t column = cells[draw][0];
        const uint8_t row = cells[draw][1];
        const uint32_t layer = cover.layers[row][column];
        const GroundCover::Effect* effect = layer < GroundCover::LAYERS ? cover.effects[layer] : nullptr;

        if (!effect || ((cover.empty[row] | cover.holes[row]) >> column & 1) != 0) {
            continue;
        }

        const uint32_t each = std::min(effect->density ? effect->density : 8u, GroundCover::MOST_IN_A_DRAW);

        for (uint32_t i = 0; i < each; i++) {
            const float across = CRandom::sfloat_(seed) * HALF + HALF;
            const float down = CRandom::sfloat_(seed) * HALF + HALF;
            const uint8_t number = shares[layer][(draw + i) % SHARES];

            if (number == NO_DOODAD || !effect->doodads[number].known || !(ModernPrograms::GrassGroundNormal(chunk, row, column, down, across).z >= STEEPEST)) {
                continue;
            }

            const GroundCover::Doodad& doodad = effect->doodads[number];
            const float turn = (CRandom::sfloat_(seed) + 1.0f) * HALF_TURN;
            const float size = (doodad.sizeLow + doodad.sizeHigh) / 2.0f + (doodad.sizeHigh - doodad.sizeLow) / 2.0f * CRandom::sfloat_(seed);
            plants.push_back({ row, column, static_cast<uint8_t>(layer * GroundCover::DOODADS + number), static_cast<uint8_t>(draw), down, across, turn, size });
        }
    }
}

bool IsInStoredShadow(const uint8_t* shadow, uint32_t shift, float down, float across) {
    if (!shadow) {
        return false;
    }

    const uint32_t side = 64u >> shift;
    const float last = static_cast<float>(side - 1);
    const auto place = [side, last](float along) { return static_cast<uint32_t>(std::clamp(along * static_cast<float>(side) / ModernPrograms::GRASS_CHUNK_SIDE, 0.0f, last)); };
    const uint32_t column = place(across);
    return (shadow[place(down) * (side / 8) + column / 8] >> (column % 8) & 1) != 0;
}

float GroundPlantsFade(float asked, float distance) {
    const float latest = distance * 0.85f;
    return std::isfinite(asked) ? std::min(asked, latest) : latest;
}
