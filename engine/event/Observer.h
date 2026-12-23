#ifndef ENGINE_SOURCE_EVENT_OBSERVER_H
#define ENGINE_SOURCE_EVENT_OBSERVER_H

#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/storm/SLock.h"

struct EventReg {
    struct EVENTCALLBACKREG;
    struct EVENTDISPATCHREG;

    uint8_t unused_0000[0x34];
};

struct EventReg::EVENTCALLBACKREG {
    uint8_t unused_0000[0x10];
};

struct EventReg::EVENTDISPATCHREG {
    uint8_t unused_0000[0x10];
};

struct LockedDataAllocator {
    CDataAllocator m_allocator;
    SCritSect m_critsect;

    LockedDataAllocator(uint32_t bytesPerData, uint32_t dataPerBlock);
};

void InputObserverDestroy();
void InputObserverInitialize();
void ObserverDestroy();
void ObserverInitialize();

inline LockedDataAllocator::LockedDataAllocator(uint32_t bytesPerData, uint32_t dataPerBlock) : m_allocator(bytesPerData, dataPerBlock) {
}

#endif
