#pragma once

#include <new>
#include "engine/storm/storm.h"

template <class T>
T* NewZerofill() {
    void* memory = SMemAlloc(sizeof(T), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY);

    if (!memory) {
        return nullptr;
    }

    return new (memory) T();
}
