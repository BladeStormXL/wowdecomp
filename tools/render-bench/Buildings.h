#ifndef TOOLS_RENDERBENCH_BUILDINGS_H
#define TOOLS_RENDERBENCH_BUILDINGS_H

#include <cstdint>

/**
 * Reads every building of the open archives with the client's readers, roots then groups, and prints the counts and
 * each refusal with its reason. Then, for damagedSeconds, reads copies of them damaged in memory: a reader must refuse
 * or accept each one without reading outside it. Each copy ends where a page that cannot be read starts, so a read past its end
 * stops the program; an address checker sees the rest.
 *
 * @return    false when a reader refused a file of the archives
 */
bool BuildingsCheck(uint32_t damagedSeconds);

#endif
