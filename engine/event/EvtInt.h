#ifndef ENGINE_SOURCE_EVENT_EVTINT_H
#define ENGINE_SOURCE_EVENT_EVTINT_H

#include <cstddef>
#include <cstdint>
#include "engine/memory/TExtraInstanceRecycler.h"
#include "engine/base/TInstanceIdTable.h"
#include "engine/base/Types.h"
#include "engine/event/CSBasePriorityQueue.h"
#include "engine/event/Event.h"
#include "engine/event/Types.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "engine/storm/SLock.h"

struct EvtHandler {
    TSLink<EvtHandler> link;
    EVENTHANDLERFUNC func;
    void* param;
    float priority;
    int32_t marker;
};

struct EvtKeyDown {
    TSLink<EvtKeyDown> link;
    KEY key;
};

struct EvtMessage : public TExtraInstanceRecyclable {
    TSLink<EvtMessage> link;
    EVENTID id;
    char data[4];
};

struct EvtTimer {
    uint32_t id;
    TSTimerPriority<uint32_t> targetTime;
    float timeout;
    EVENTHANDLERFUNC handler;
    void* param;
    EVENTHANDLERGUIDFUNC guidHandler;
    uint32_t unused_0024;
    uint64_t guidParam;
    void* guidParam2;
    uint32_t unused_0034;
};

template <class T>
class EvtIdTable {
    private:
    TSGrowableArray<T> m_allocArray;
    TSGrowableArray<uint32_t> m_freeArray;

    public:
    uint32_t Alloc();
    void Free(uint32_t id);

    uint32_t Count() const { // (inferred)
        return this->m_allocArray.Count();
    }

    T& operator[](uint32_t id) {
        return this->m_allocArray[id];
    }
};

template <class T>
class TInstanceId : public TSLinkedNode<T> {
    public:
    INSTANCEID m_id;

    TInstanceId();
    virtual ~TInstanceId();
};

template <class T, int bucketCount>
class TSingletonInstanceId : public TInstanceId<T> {
    public:
    static TInstanceIdTable<T, bucketCount> s_idTable;
};

struct EvtContext : public TSingletonInstanceId<EvtContext, 8> {
    // Runtime scheduler state, separate from context-creation debug flags.
    enum : uint32_t {
        SCHED_NONE = 0,
        SCHED_INITIALIZED = 1,
        SCHED_INTERACTIVE = 2,
        SCHED_PAINT_PENDING = 4,
    };

    // Flags consumed only by IEvtSchedulerCreateContext; raw API remains uint32.
    enum : uint32_t {
        DEBUG_CALL_CONTEXT = 1,
        DEBUG_START_WATCHDOG = 2,
    };

    mutable SCritSect m_critsect;
    uint32_t m_currTime;
    private:
    SCHEDSTATE m_schedState;

    public:
    TSTimerPriority<uint32_t> m_schedNextWakeTime;
    private:
    uint32_t m_schedLastIdle;
    uint32_t m_schedFlags;
    uint32_t m_schedIdleTime;
    uint32_t m_schedInitialIdleTime;
    public:
    uint32_t m_schedWeight;
    uint32_t m_schedSmoothWeight;
    int32_t m_schedRebalance;
    private:
    TSExplicitList<EvtHandler, offsetof(EvtHandler, link)> m_queueHandlerList[EVENTIDS];
    public:
    TSExplicitList<EvtMessage, offsetof(EvtMessage, link)> m_queueMessageList;
    private:
    uint32_t m_queueSyncButtonState;
    TSExplicitList<EvtKeyDown, offsetof(EvtKeyDown, link)> m_queueSyncKeyDownList;
    public:
    EvtIdTable<EvtTimer*> m_timerIdTable;
    TSPriorityQueue<EvtTimer> m_timerQueue;
    HPROPCONTEXT m_propContext;
    void* m_callContext;
    int32_t m_startWatchdog;

    EvtContext(uint32_t flags, uint32_t idleTime, uint32_t schedWeight, void* callContext, int32_t startWatchdog);
    ~EvtContext();

    bool IsCurrentContext() const {
        return !this->m_id || this->m_id == reinterpret_cast<uintptr_t>(EventGetCurrentContext());
    }

    bool SchedGetClosed() const {
        return this->SchedGetState() == SCHEDSTATE_CLOSED;
    }

    bool SchedGetDestroyed() const { // (inferred)
        return this->SchedGetState() == SCHEDSTATE_DESTROYED;
    }

    void SchedClose() { // (inferred)
        this->m_critsect.Enter();
        if (this->m_schedState == SCHEDSTATE_ACTIVE) {
            this->m_schedState = SCHEDSTATE_CLOSED;
        }
        this->m_critsect.Leave();
    }

    void SchedSetDestroyed() { // (inferred)
        this->m_critsect.Enter();
        this->m_schedState = SCHEDSTATE_DESTROYED;
        this->m_critsect.Leave();
    }

    private:
    SCHEDSTATE SchedGetState() const { // (inferred)
        this->m_critsect.Enter();
        const SCHEDSTATE state = this->m_schedState;
        this->m_critsect.Leave();
        return state;
    }

    public:
    uint32_t SchedGetLastIdle() const { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        return this->m_schedLastIdle;
    }

    void SchedSetLastIdle(uint32_t time) { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_schedLastIdle = time;
    }

    uint32_t SchedGetFlags() const { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        return this->m_schedFlags;
    }

    void SchedAddFlags(uint32_t flags) { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_schedFlags |= flags;
    }

    void SchedRemoveFlags(uint32_t flags) { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_schedFlags &= ~flags;
    }

    uint32_t SchedGetIdleTime() const { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        return this->m_schedIdleTime;
    }

    uint32_t SchedGetInitialIdleTime() const { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        return this->m_schedInitialIdleTime;
    }

    TSExplicitList<EvtHandler, offsetof(EvtHandler, link)>& QueueGetHandlerList(EVENTID id) { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        STORM_ASSERT(id >= 0 && id < EVENTIDS);
        return this->m_queueHandlerList[id];
    }

    void QueueLockSyncKeys() { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_critsect.Enter();
    }

    void QueueUnlockSyncKeys() { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_critsect.Leave();
    }

    TSExplicitList<EvtKeyDown, offsetof(EvtKeyDown, link)>& QueueGetSyncKeys() { // (inferred)
        return this->m_queueSyncKeyDownList;
    }

    bool QueueCheckSyncButton(MOUSEBUTTON button) const { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        return (this->m_queueSyncButtonState & button) != 0;
    }

    void QueueSetSyncButtons(uint32_t buttons) { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_queueSyncButtonState |= buttons;
    }

    void QueueClearSyncButtons(uint32_t buttons) { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_queueSyncButtonState &= ~buttons;
    }

    void TimerLock() { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_critsect.Enter();
    }

    void TimerUnlock() { // (inferred)
        STORM_ASSERT(IsCurrentContext());
        this->m_critsect.Leave();
    }
};

template <class T>
TInstanceId<T>::TInstanceId() {
    this->m_id = 0;
}

template <class T>
TInstanceId<T>::~TInstanceId() {
}

template <class T, int bucketCount>
TInstanceIdTable<T, bucketCount> TSingletonInstanceId<T, bucketCount>::s_idTable;

template <class T>
uint32_t EvtIdTable<T>::Alloc() {
    uint32_t id;

    if (this->m_freeArray.Count()) {
        id = this->m_freeArray.m_data[this->m_freeArray.Count() - 1];
        this->m_freeArray.SetCount(this->m_freeArray.Count() - 1);
    } else {
        id = this->m_allocArray.Count();

        if (id < 1) {
            id = 1;
        }

        this->m_allocArray.GrowToFit(id, 1);
    }

    return id;
}

template <class T>
void EvtIdTable<T>::Free(uint32_t id) {
    STORM_ASSERT(id < m_allocArray.Count());
    this->m_freeArray.New(id);
}

#endif
