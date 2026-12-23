#include <cstdint>
#include "engine/base/SIMD.h"
#include "engine/storm/storm.h"

void* SIMD::AllocA16(uint32_t size, const char* fileName, int32_t lineNumber) {
    uint8_t* ptr = static_cast<uint8_t*>(SMemAlloc(size + 16, fileName, lineNumber, 0));

    if (!ptr) {
        return nullptr;
    }

    uint8_t pad = static_cast<uint8_t>(16 - (reinterpret_cast<uintptr_t>(ptr) & 0xF));
    ptr += pad;
    ptr[-1] = pad;

    return ptr;
}

void SIMD::FreeA16(void* ptr) {
    if (ptr) {
        uint8_t* base = static_cast<uint8_t*>(ptr) - static_cast<uint8_t*>(ptr)[-1];
        delete[] base;
    }
}
