#ifndef TOOLS_RENDERBENCH_QUERIES_H
#define TOOLS_RENDERBENCH_QUERIES_H

#include <cstdint>
#include "engine/math/C3Vector.h"

/**
 * The answers of the world's queries around a place, as text: one line a point, every float as its bits.
 *
 * Two builds that answer the same give the same file, byte for byte. The points are the same in every run: they come
 * from the place and from a generator of their own. Each point asks for the height of the ground, lines down, up and
 * sideways with several sets of flags, the liquid, the triangles and the facets of a box, and what an object put there
 * is told: the building and the group it is in, its area, the type of its ground, its liquid and its light.
 *
 * @param path      the file written
 * @param center    the middle of the points; half of them lie within 20 yards of it, the others within 90
 * @param count     how many points
 * @return          false when the file cannot be written or the probe cannot be made
 */
bool QueriesWrite(const char* path, const C3Vector& center, uint32_t count);

#endif
