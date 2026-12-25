// The operator new of the whole test, in place of the library's: it counts what the heap holds, and makes an allocation of a
// thread fail when a check asks for it. The translator's pieces of memory do not come from operator new: they come from here
// only between TakePiecesHere(true) and TakePiecesHere(false).

#include <atomic>
#include <cstdlib>
#include <new>
#include <stdexcept>
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace {

std::atomic<int64_t> g_held = 0;

thread_local uint64_t t_asked = 0;
thread_local uint64_t t_failsAt = UINT64_MAX;
thread_local bool t_failsOn = false;
thread_local bool t_failed = false;

thread_local uint64_t t_pieces = 0;
thread_local uint64_t t_longPiece = UINT64_MAX;

/// Null when the calling thread asked for this one to fail, or when there is no memory.
void* Allocate(size_t bytes) noexcept {
    const uint64_t number = t_asked++;

    if (number == t_failsAt || (number > t_failsAt && t_failsOn)) {
        t_failed = true;
        return nullptr;
    }

    void* const memory = std::malloc(bytes ? bytes : 1);

    if (memory) {
        g_held.fetch_add(1, std::memory_order_relaxed);
    }

    return memory;
}

void* AllocateOrThrow(size_t bytes) {
    void* const memory = Allocate(bytes);

    if (!memory) {
        throw std::bad_alloc();
    }

    return memory;
}

void Free(void* memory) noexcept {
    if (memory) {
        g_held.fetch_sub(1, std::memory_order_relaxed);
        std::free(memory);
    }
}

void* TakePiece(size_t bytes) {
    if (t_pieces++ == t_longPiece) {
        throw std::length_error("a piece made too long");
    }

    return Allocate(bytes);
}

} // namespace

void* operator new(size_t bytes) {
    return AllocateOrThrow(bytes);
}

void* operator new[](size_t bytes) {
    return AllocateOrThrow(bytes);
}

void* operator new(size_t bytes, const std::nothrow_t&) noexcept {
    return Allocate(bytes);
}

void* operator new[](size_t bytes, const std::nothrow_t&) noexcept {
    return Allocate(bytes);
}

void operator delete(void* memory) noexcept {
    Free(memory);
}

void operator delete[](void* memory) noexcept {
    Free(memory);
}

void operator delete(void* memory, size_t) noexcept {
    Free(memory);
}

void operator delete[](void* memory, size_t) noexcept {
    Free(memory);
}

void operator delete(void* memory, const std::nothrow_t&) noexcept {
    Free(memory);
}

void operator delete[](void* memory, const std::nothrow_t&) noexcept {
    Free(memory);
}

namespace ModernProgramsTest {

int64_t HeldAllocations() {
    return g_held.load(std::memory_order_relaxed);
}

uint64_t AllocationsAsked() {
    return t_asked;
}

void FailAllocation(uint64_t after, bool andAllTheNext) {
    t_failed = false;
    t_failsOn = andAllTheNext;
    t_failsAt = t_asked + after;
}

bool StopFailingAllocations() {
    t_failsAt = UINT64_MAX;
    t_failsOn = false;
    return t_failed;
}

void TakePiecesHere(bool here) {
    ModernPrograms::SetTranslatorMemoryFunctions(here ? TakePiece : nullptr, here ? Free : nullptr);
}

uint64_t PiecesTaken() {
    return t_pieces;
}

void LengthenPiece(uint64_t after) {
    t_longPiece = after == UINT64_MAX ? UINT64_MAX : t_pieces + after;
}

} // namespace ModernProgramsTest
