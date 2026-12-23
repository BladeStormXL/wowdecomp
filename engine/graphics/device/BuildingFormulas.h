#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/world-programs/Records.h"

/**
 * What the file of a newer building says of a material.
 */
struct BuildingSurface {
    /// Its number of a shader.
    uint32_t shader = 0;
    /// Texture words (WorldRenderer::TextureWord), in the order of the file. Number 0 for a texture that is missing.
    std::span<const uint32_t> textures;
    /// Whether it repeats its textures past their edges, or holds the color of the edge.
    bool wrapU = true;
    bool wrapV = true;
};

/**
 * How many textures the formula of a number of a shader reads, the first ones of the file: the others need no memory.
 */
uint32_t BuildingTextureCount(uint32_t shader);

/**
 * Finds the formula of a material, and writes in its record the textures the formula reads and the flags it needs beside those of
 * the caller. Every number has a formula: a surface drawn plainer is better than a hole, and a file may come from anyone.
 *
 * A material that lacks a texture its number needs is drawn solid, with one texture: a white one in the place of another would be
 * layered or reflected.
 *
 * Its choice to repeat goes to every texture that is read where the file says: two layers must not slide apart. What is reflected
 * is read where the program says, from -1 to 1, and always repeats.
 *
 * @return GXVK_FORMULA_BUILDING_*, for WorldPipeline::formula
 */
uint32_t SetBuildingMaterial(GxVk::MaterialGpu& record, const BuildingSurface& material);
