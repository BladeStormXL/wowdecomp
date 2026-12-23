#include <cstdint>
#include "engine/base/FileCache.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "engine/storm/SLock.h"

// STATIC: 0x00B415F0
static TSHashTable<PrefetchNode, HASHKEY_STRI> s_activeFiles;

// STATIC: 0x00B41618
static TSHashTable<UncachableNode, HASHKEY_STRI> s_uncachableFiles;

// STATIC: 0x00B41640
static SCritSect s_critSect;

static void STORMAPI IBaseFileWaitForLoad(SOVERLAPPED* overlapped) {
}

// INLINED
PrefetchNode::PrefetchNode() {
    this->buffer = nullptr;
    this->refCount = 0;
    SFile::CreateOverlapped(&this->overlapped);
}

// INLINED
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

// VERIFY: 3f61d363 manual
// OFFSET: 0x0047C600
void BaseFileDestroy() {
    s_critSect.Enter();
    s_activeFiles.Clear();
    s_uncachableFiles.Clear();
    s_critSect.Leave();
}
