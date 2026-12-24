#pragma once

#include <cstdint>

/**
 * Follows what every model of the open archives is drawn with, from the structures of the readers (engine/models/data) to the material
 * and the formula of each batch, and draws nothing.
 *
 * A stock model is also followed as the client draws it today, by the functions of CM2Shared on the structures of the file: each batch
 * that is drawn must have the same place, effect, textures, coordinates, wraps, transforms, opacity, material, formula and flags.
 *
 * For the newer models it prints how many models and batches ask for each effect, with their textures, coordinates, blends and later
 * weights, and which of them have a formula.
 *
 * @param kinds  1: the stock models; 2: the newer ones; 3: both. With 4 too, the effects of each newer model, a line each
 * @return       false for a difference, or a file a reader refuses
 */
bool ModelBatchesCheck(uint32_t kinds);
