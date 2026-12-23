#pragma once

#include <cstdint>

/**
 * What draws the material of a newer building.
 */
struct BuildingFormula {
    /// GXVK_FORMULA_BUILDING_*, for WorldPipeline::formula.
    uint32_t formula = 0;
    /// GXVK_MATERIAL_*, for MaterialGpu::flags beside those the caller has of its own.
    uint32_t materialFlags = 0;
};

/**
 * Finds the formula of a material by the number its file gives. Every number has one: a surface drawn plainer is better than a
 * hole, and a file may come from anyone.
 *
 * @param shader  the number of the file
 * @param textures  the textures the file has, a bit each, its first in bit 0. A surface that lacks one of those its number needs
 *                  is drawn solid with the first alone: a white one in the place of another would be layered or reflected
 */
BuildingFormula FindBuildingFormula(uint32_t shader, uint32_t textures);
