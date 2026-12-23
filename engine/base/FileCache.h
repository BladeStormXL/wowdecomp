#ifndef ENGINE_SOURCE_BASE_FILECACHE_H
#define ENGINE_SOURCE_BASE_FILECACHE_H

#include <cstdint>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/stpl.h"

struct PrefetchNode : TSHashObject<PrefetchNode, HASHKEY_STRI> {
    /* 0018 */ void* buffer;
    /* 001C */ uint32_t size;
    /* 0020 */ SOVERLAPPED overlapped;
    /* 0028 */ int32_t refCount;

    PrefetchNode();
    ~PrefetchNode();
};

struct UncachableNode : TSHashObject<UncachableNode, HASHKEY_STRI> {
};

void BaseFileDestroy();
void BaseFileInitialize();

#endif
