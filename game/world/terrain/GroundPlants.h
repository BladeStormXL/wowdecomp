#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "engine/graphics/device/modern-programs/Grass.h"

/** What grows on a chunk of ground, as its map file and the rows of the ground effects say it. */
struct GroundCover {
    static constexpr uint32_t LAYERS = 16;
    static constexpr uint32_t DOODADS = 4;

    /// A doodad of an effect.
    struct Doodad {
        /// False: the effect names none here, or the table has no such row. The plants after it stay where they are.
        bool known = false;
        /// The least and the greatest size.
        float sizeLow = 1.0f;
        float sizeHigh = 1.0f;
    };

    struct Effect {
        /// How many plants each time one of its cells is drawn, MOST_IN_A_DRAW at most. 0 is taken as 8.
        uint32_t density = 0;
        std::array<Doodad, DOODADS> doodads;
        /// The share of each doodad, of any sum: percentages in the newer tables.
        std::array<float, DOODADS> weights = {};
    };

    static constexpr uint32_t MOST_IN_A_DRAW = 64;

    /// The layer whose effect grows in each cell, [row][column].
    std::array<std::array<uint8_t, ModernPrograms::GRASS_CELLS>, ModernPrograms::GRASS_CELLS> layers = {};
    /// Bit column of byte row: the cell is a hole; the cell is left empty.
    std::array<uint8_t, ModernPrograms::GRASS_CELLS> holes = {};
    std::array<uint8_t, ModernPrograms::GRASS_CELLS> empty = {};
    /// The effect of each layer. Null: none.
    std::array<const Effect*, LAYERS> effects = {};
};

/**
 * Sets the plants of a chunk as the detail doodads are set, from the same random numbers: a cell is drawn density times,
 * and as many plants as its effect says are set in it, each time it is drawn. Ground that is too steep stays bare. The same
 * chunk always has the same plants.
 *
 * Doodad i of layer n is number n * GroundCover::DOODADS + i of GrassChunk::doodads. The shares are spread over 100
 * places, which is deduced from the newer tables giving them as percentages.
 *
 * @param chunk    its place on the map and its heights are read; without all its heights it has no plant
 * @param density  GrassPlanting::density, held under GRASS_FULL_DENSITY
 * @param plants   emptied first; what ModernPrograms::PlantGrass takes
 * @param upTo     only the plants whose GrassPlant::density is under this are set: the same ones as with all the others
 */
void SetGroundPlants(const ModernPrograms::GrassChunk& chunk, const GroundCover& cover, uint32_t density, std::vector<ModernPrograms::GrassPlant>& plants, uint32_t upTo = ModernPrograms::GRASS_FULL_DENSITY);

/**
 * Whether a place of a chunk lies in the shadow its map file holds.
 *
 * @param shadow   the places from the corner on, row after row, a bit each, the lowest one first; null: no shadow
 * @param shift    TerrainTile::weightsShift: a side has 64 places, halved this many times
 * @param down     how far from the corner down the rows, held inside the chunk; and across the columns
 */
bool IsInStoredShadow(const uint8_t* shadow, uint32_t shift, float down, float across);

/// Where plants that are drawn up to a distance start to fade: where it is asked, but no later than the detail doodads do.
/// For GrassSettings::groundEffectFade.
float GroundPlantsFade(float asked, float distance);
