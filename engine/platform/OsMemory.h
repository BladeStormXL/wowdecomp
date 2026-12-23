#pragma once

#include <cstddef>

void* OsAllocNear(const void* anchor, size_t size);
void OsFreeNear(void* ptr);
