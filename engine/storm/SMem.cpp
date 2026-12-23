#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <winerror.h>
#include <malloc.h>
#include "engine/storm/storm.h"

static int32_t s_exitonfailure = 1;

static int32_t s_heaptracking = 1;

void STORMAPI SMemSetDebugFlags(uint32_t flags, uint8_t changeMask) {
    if (changeMask & SMEM_DEBUG_NOEXITONFAILURE) {
        s_exitonfailure = (flags & SMEM_DEBUG_NOEXITONFAILURE) == 0;
    }

    if (changeMask & SMEM_DEBUG_HEAPTRACKING) {
        s_heaptracking = (flags & SMEM_DEBUG_HEAPTRACKING) != 0;
    }
}

static void FatalError(size_t bytes, const char* filename, int32_t linenumber) {
    char buffer[128];
    sprintf(buffer, "Requested %u bytes of memory", static_cast<uint32_t>(bytes));

    SErrDisplayError(STORM_ERROR_NOT_ENOUGH_MEMORY, filename, linenumber, buffer, s_exitonfailure == 0, 1, 0x11111111);

    if (s_exitonfailure) {
        StormExitProcess(1);
    }
}

void* STORMAPI SMemAlloc(size_t bytes, const char* filename, int32_t linenumber, uint32_t flags) {
    size_t size = (bytes + 7) & ~static_cast<size_t>(7);
    void* ptr = (flags & SMEM_FLAG_ZEROMEMORY) ? calloc(1, size) : malloc(size);

    if (!ptr) {
        FatalError(bytes, filename, linenumber);
        return nullptr;
    }

    _msize(ptr);

    return ptr;
}

int32_t STORMAPI SMemFree(void* ptr, const char* filename, int32_t linenumber, uint32_t flags) {
    if (ptr) {
        _msize(ptr);
        free(ptr);
    }

    return 1;
}

int32_t STORMAPI SMemIsValidPointer(void* ptr, size_t bytes, uint32_t flags) {
    return 1;
}

void* STORMAPI SMemReAlloc(void* ptr, size_t bytes, const char* filename, int32_t linenumber, uint32_t flags) {
    if (flags == SMEM_REALLOC_NULL) {
        return nullptr;
    }

    if (!ptr) {
        return SMemAlloc(bytes, filename, linenumber, flags);
    }

    size_t oldsize = _msize(ptr);

    if (flags & SMEM_FLAG_NOREALLOC) {
        return nullptr;
    }

    size_t size = (bytes + 7) & ~static_cast<size_t>(7);
    void* newptr = realloc(ptr, size);

    if (!newptr) {
        if (size) {
            FatalError(bytes, filename, linenumber);
        }

        return nullptr;
    }

    size_t newsize = _msize(newptr);

    if (s_heaptracking && newptr != ptr) {
        DebugLog(-1, "[%08lx] REALLOC %10d bytes <-- [%08lx]/%d, requested=%d (%s: %d)\n", newptr, newsize, ptr, oldsize, bytes, filename, linenumber);
    }

    if (oldsize < bytes && (flags & SMEM_FLAG_ZEROMEMORY)) {
        memset(static_cast<uint8_t*>(newptr) + oldsize, 0, bytes - oldsize);
    }

    return newptr;
}

// The address checker brings its own operators and does not link with others in their place.
#if !defined(__SANITIZE_ADDRESS__) && !(defined(__has_feature) && __has_feature(address_sanitizer))
void* operator new(size_t bytes) {
    return SMemAlloc(bytes, "new", SLOG_FUNCTION, 0);
}

void operator delete(void* ptr) noexcept {
    if (ptr) {
        SMemFree(ptr, "delete", SLOG_FUNCTION, 0);
    }
}

void operator delete[](void* ptr) noexcept {
    if (ptr) {
        SMemFree(ptr, "delete[]", SLOG_FUNCTION, 0);
    }
}
#endif

int32_t STORMAPI SMemDestroy() {
    return 1;
}

void STORMAPI SMemInitialize() {
}
