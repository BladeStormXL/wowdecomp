#pragma once

#include <cstdint>

/**
 * Follows what every model of the open archives is drawn with, from the structures of the readers (engine/models/data) to the material
 * and the formula of each batch, and draws nothing.
 *
 * A stock model is also followed as the client draws it today, by the functions of CM2Shared on the structures of the file. The same
 * batches must be drawn, in the same order, and each must have:
 * - the same effect, section, layer, priority, colour, blend and flags of its material;
 * - for each of its textures the same texture, wrap, transform and coordinates, and the opacity of the batch;
 * - the same surfaces in common with others, and the same formula, unread inputs and record of the material.
 *
 * model-batches.txt, in the run folder, has a line for each skin, with the count of its drawn batches and a number made of all of the
 * above. Two builds that draw the same write the same file.
 *
 * For the newer models it prints how many models and batches ask for each effect, with their textures, coordinates, blends and later
 * weights, and which of them have a formula.
 *
 * @param kinds  1: the stock models; 2: the newer ones; 3: both. With 4 too, the effects of each newer model, a line each
 * @return       false for a difference, a file a reader refuses, or when there is no model of a kind asked for. A file that is missing is
 *               counted and printed: an archive may list a model it no longer has, and a model may name a skin that is nowhere
 */
bool ModelBatchesCheck(uint32_t kinds);
