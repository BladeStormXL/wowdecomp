#ifndef ENGINE_SOURCE_OS_OSMEMORY_H
#define ENGINE_SOURCE_OS_OSMEMORY_H

#include <cstddef>

void* OsAllocNear(const void* anchor, size_t size);
void OsFreeNear(void* ptr);

#endif
