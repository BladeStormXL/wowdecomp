#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/event/EvtInt.h"

struct EvtContext;

class EvtContextQueue : public TSPriorityQueue<EvtContext> {
    public:
    EvtContextQueue();
};

inline EvtContextQueue::EvtContextQueue() : TSPriorityQueue<EvtContext>(offsetof(EvtContext, m_schedNextWakeTime)) {
}
