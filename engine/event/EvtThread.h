#ifndef ENGINE_SOURCE_EVENT_EVTTHREAD_H
#define ENGINE_SOURCE_EVENT_EVTTHREAD_H

#include <cstddef>
#include <cstdint>
#include "engine/event/EvtContextQueue.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"

struct EvtThread;

struct EvtThread : public TSLinkedNode<EvtThread> {
    /* 0008 */ uint32_t m_threadSlot;
    /* 000C */ uint32_t m_threadCount;
    /* 0010 */ uint32_t m_weightTotal;
    /* 0014 */ uint32_t m_weightAvg;
    /* 0018 */ uint32_t m_contextCount;
    /* 001C */ uint32_t m_rebalance;
    /* 0020 */ SEvent m_wakeEvent;
    /* 0024 */ EvtContextQueue m_contextQueue;

    EvtThread();
};

// INLINED
inline EvtThread::EvtThread() : m_wakeEvent(0, 0) {
}

#endif
