#ifndef ENGINE_SOURCE_EVENT_EVTTHREAD_H
#define ENGINE_SOURCE_EVENT_EVTTHREAD_H

#include <cstddef>
#include <cstdint>
#include "engine/event/EvtContextQueue.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"

struct EvtThread;

struct EvtThread : public TSLinkedNode<EvtThread> {
    uint32_t m_threadSlot;
    uint32_t m_threadCount;
    uint32_t m_weightTotal;
    uint32_t m_weightAvg;
    uint32_t m_contextCount;
    uint32_t m_rebalance;
    SEvent m_wakeEvent;
    EvtContextQueue m_contextQueue;

    EvtThread();
};

inline EvtThread::EvtThread() : m_wakeEvent(0, 0) {
}

#endif
