#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Building.h"

/** The slices of a view that lamps reach, from the first to before the last. */
struct LampSlices {
    uint32_t first = 0;
    uint32_t last = 0;
};

/// The numbers FillLampCells writes for a cut.
constexpr uint32_t LampCellWords(const ModernPrograms::BuildingCells& cells) {
    return cells.across * cells.down * cells.slices * ModernPrograms::BUILDING_CELL_WORDS;
}

/**
 * Whether the light of a lamp may come into a view, at any distance. A lamp that is in a cell of FillLampCells does.
 */
bool ReachesView(const ModernPrograms::Frame& frame, const ModernPrograms::BuildingLamp& lamp);

/**
 * Finds which lamps reach each part of a view, as ModernPrograms::BuildingCells describes the lists. A lamp is in every cell its light
 * reaches, and in some around it. Where more reach a cell than it holds, the first ones are in it: the caller gives the nearest first.
 *
 * @param lamps  the place of a lamp here is its number in the lists
 * @param to     LampCellWords(cells). Past the count of a cell its numbers are what they were
 * @return the slices with a lamp in them
 */
LampSlices FillLampCells(const ModernPrograms::Frame& frame, const ModernPrograms::BuildingCells& cells, std::span<const ModernPrograms::BuildingLamp> lamps, std::span<uint32_t> to);
