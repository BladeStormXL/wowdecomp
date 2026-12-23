#include <cstdint>
#include "engine/base/FileCache.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "engine/storm/SLock.h"

static TSHashTable<PrefetchNode, HASHKEY_STRI> s_activeFiles;

static TSHashTable<UncachableNode, HASHKEY_STRI> s_uncachableFiles;

static SCritSect s_critSect;

static void STORMAPI IBaseFileWaitForLoad(SOVERLAPPED* overlapped) {
}

PrefetchNode::PrefetchNode() {
    this->buffer = nullptr;
    this->refCount = 0;
    SFile::CreateOverlapped(&this->overlapped);
}

PrefetchNode::~PrefetchNode() {
    STORM_ASSERT(this->refCount == 0);

    if (this->buffer) {
        IBaseFileWaitForLoad(&this->overlapped);
        SMemFree(this->buffer, __FILE__, __LINE__, 0);
    }

    SFile::DestroyOverlapped(&this->overlapped);
}

void BaseFileInitialize() {
}

void BaseFileDestroy() {
    s_critSect.Enter();
    s_activeFiles.Clear();
    s_uncachableFiles.Clear();
    s_critSect.Leave();
}
