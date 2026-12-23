#pragma once

#include <cstddef>
#include <cstdint>

namespace SIMD {
    void* AllocA16(uint32_t size, const char* fileName, int32_t lineNumber);
    void FreeA16(void* ptr);
}
