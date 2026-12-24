#pragma once

#include <cstdint>

/**
 * The light of the day and night code at many places, as text: one line a question, every colour as its bytes and
 * every number as its bits. Two builds that answer the same give the same file, byte for byte.
 *
 * The questions are the same in every run: they come from the rows of the light table and from a generator of their
 * own. Each one names a map, a place, a time of day, how strong the storm is, whether the camera is under water, the
 * far clip and the kind of fog; some add zone lights. The answer is what the place gets before the camera's own
 * liquid and flash are applied: the bands, then the two lights and the shadow colour made of them. Every sixteenth
 * question asks one set of light parameters alone.
 *
 * @param path     the file written
 * @param count    how many questions
 * @return         false when the file cannot be written
 */
bool LightAnswersWrite(const char* path, uint32_t count);
