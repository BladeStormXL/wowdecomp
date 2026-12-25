#pragma once

#include <cstdint>

/**
 * Follows what every model of the open archives is drawn with, from the structures of the readers (engine/models/data) to the material
 * and the formula of each batch, and draws nothing.
 *
 * model-batches.txt, in the run folder, has a line for each skin, with the count of its drawn batches and a number made of all they are
 * drawn with: which batches, in which order, their effect, section, layer, priority, colour, blend and flags; their textures with the
 * wrap, the transform, the coordinates and the opacity; the surfaces they share and the draws they may join; the formula, its unread
 * inputs and the record of the material. Two builds that draw the same write the same file.
 *
 * For the stock models it prints how many the programs of the newer client have nothing for, and why, and writes them to
 * model-refused.txt: such a model is drawn whole by the programs of the game.
 *
 * For the newer models it prints how many models and batches ask for each effect, with their textures, coordinates, blends and later
 * weights, and which of them have a formula.
 *
 * @param kinds  1: the stock models; 2: the newer ones; 3: both. With 4 too, the effects of each newer model, a line each
 * @return       false for a file a reader refuses, or when there is no model of a kind asked for. A file that is missing is
 *               counted and printed: an archive may list a model it no longer has, and a model may name a skin that is nowhere
 */
bool ModelBatchesCheck(uint32_t kinds);
