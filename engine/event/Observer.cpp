#include <cstdint>
#include <typeinfo>
#include "engine/base/RefCount.h"
#include "engine/event/Observer.h"
#include "engine/storm/storm.h"

static TRefCnt* s_inputObserver;

static LockedDataAllocator s_eventRegAllocator(sizeof(EventReg), 1024);

static LockedDataAllocator s_callbackRegAllocator(sizeof(EventReg::EVENTCALLBACKREG), 256);

static LockedDataAllocator s_dispatchRegAllocator(sizeof(EventReg::EVENTDISPATCHREG), 1024);

void InputObserverInitialize() {
}

void InputObserverDestroy() {
    if (s_inputObserver && --s_inputObserver->m_refcnt == 0) {
        s_inputObserver->DeleteSelf();
    }

    s_inputObserver = nullptr;
}

void ObserverInitialize() {
}

void ObserverDestroy() {
    s_eventRegAllocator.m_allocator.Clear(typeid(EventReg).name(), SLOG_OBJECT, 1);
    s_callbackRegAllocator.m_allocator.Clear(typeid(EventReg::EVENTCALLBACKREG).name(), SLOG_OBJECT, 1);
    s_dispatchRegAllocator.m_allocator.Clear(typeid(EventReg::EVENTDISPATCHREG).name(), SLOG_OBJECT, 1);
}
