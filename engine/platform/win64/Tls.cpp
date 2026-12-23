#if defined(WOWDECOMP_ARCH_64)

#include <cstdint>
#include <windows.h>
#include "engine/platform/Tls.h"
#include "engine/storm/storm.h"

uint32_t OsTlsAlloc() {
    uint32_t tlsIndex = TlsAlloc();
    STORM_ASSERT(tlsIndex != TLS_OUT_OF_INDEXES);
    return tlsIndex;
}

// The system gives indexes past the first 64 once these are taken, so only the index of a failed OsTlsAlloc is refused.
void OsTlsFree(uint32_t index) {
    STORM_ASSERT(index != TLS_OUT_OF_INDEXES);
    TlsFree(index);
}

void* OsTlsGetValue(uint32_t index) {
    STORM_ASSERT(index != TLS_OUT_OF_INDEXES);
    return TlsGetValue(index);
}

// OFFSET: 0x0086D6E0
int32_t OsTlsSetValue(uint32_t index, void* value) {
    int32_t set = TlsSetValue(index, value);
    STORM_ASSERT(set); // 3.0: "set"
    return set;
}

#endif
