#include <cstdint>
#include "engine/base/Prop.h"
#include "engine/event/Event.h"
#include "engine/event/EvtInt.h"
#include "engine/event/EvtInput.h"
#include "engine/event/EvtQueue.h"
#include "engine/event/EvtSched.h"
#include "engine/event/EvtTimer.h"
#include "engine/event/Observer.h"
#include "engine/platform/Input.h"
#include "engine/storm/storm.h"

void EventInitialize(uint32_t threadCount, int32_t netServer) {
    ObserverInitialize();
    InputObserverInitialize();
    IEvtQueueInitialize();
    IEvtInputInitialize();

    if (threadCount < 1) {
        threadCount = 1;
    }

    IEvtSchedulerInitialize(threadCount, netServer);
    OsInputSetEventPollProc(EventForceIdleProcessing);
}

void EventDestroy() {
    OsInputSetEventPollProc(nullptr);
    IEvtSchedulerDestroy();
    IEvtInputDestroy();
    IEvtQueueDestroy();
    InputObserverDestroy();
    ObserverDestroy();
}

void EventDoMessageLoop() {
    IEvtSchedulerProcess();
}

void EventInitiateShutdown() {
    IEvtSchedulerShutdown();
}

HEVENTCONTEXT EventCreateContextEx(int32_t interactive, EVENTHANDLERFUNC initializeHandler, EVENTHANDLERFUNC destroyHandler, uint32_t idleTime, uint32_t debugFlags) {
    return IEvtSchedulerCreateContext(interactive, initializeHandler, destroyHandler, idleTime, debugFlags);
}

void EventSetConfirmCloseCallback(int32_t (*callback)(void*), void* param) {
    IEvtInputSetConfirmCloseCallback(callback, param);
}

HEVENTCONTEXT EventGetCurrentContext() {
    return static_cast<HEVENTCONTEXT>(PropGet(PROP_EVENTCONTEXT));
}

#if defined(WOWDECOMP_ASSERTIONS)
bool EventIsContextInteractive() {
    int32_t findMask;
    auto& table = TSingletonInstanceId<EvtContext, 8>::s_idTable;
    EvtContext* context = table.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (!context) {
        return false;
    }

    bool interactive = IEvtSchedulerIsContextInteractive(context) != 0;

    if (findMask != -1) {
        table.Unlock(findMask & 7, findMask >= 8);
    }

    return interactive;
}
#endif

int32_t EventIsButtonDown(MOUSEBUTTON button) {
    int32_t result = 0;
    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        result = IEvtQueueCheckSyncMouseState(context, button);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }

    return result;
}

int32_t EventIsKeyDown(KEY key) {
    int32_t result = 0;
    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        result = IEvtQueueCheckSyncKeyState(context, key);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }

    return result;
}

void EventPostCloseEx(HEVENTCONTEXT contextHandle) {
    if (!contextHandle) {
        contextHandle = EventGetCurrentContext();
    }

    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(contextHandle)), 0, &findMask, 0, 1);

    if (context) {
        CloseContext(context);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }
}

int32_t EventQueuePost(HEVENTCONTEXT contextHandle, EVENTID id, const void* data, uint32_t bytes) {
    if (!contextHandle) {
        contextHandle = EventGetCurrentContext();
    }

    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(contextHandle)), 0, &findMask, 0, 1);

    if (!context) {
        return 0;
    }

    bool destroyed = context->SchedGetDestroyed();

    int32_t result;

    if (destroyed) {
        result = 0;
    } else {
        IEvtQueuePost(context, id, data, bytes);
        result = 1;
    }

    if (findMask != -1) {
        TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
    }

    return result;
}

void EventRegisterEx(EVENTID id, EVENTHANDLERFUNC handler, void* param, float priority) {
    if (id < 0 || id >= EVENTIDS || !handler) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        IEvtQueueRegister(context, id, handler, param, priority);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }
}

void EventUnregisterEx(EVENTID id, EVENTHANDLERFUNC handler, void* param, uint32_t flags) {
    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        IEvtQueueUnregister(context, id, handler, param, flags);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }
}

int32_t EventInputProcess(HEVENTCONTEXT contextHandle) {
    int32_t result = 0;

    if (!contextHandle) {
        contextHandle = EventGetCurrentContext();
    }

    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(contextHandle)), 0, &findMask, 0, 1);

    if (context) {
        int32_t shutdown;
        result = IEvtInputProcess(context, &shutdown);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }

    return result;
}

uint32_t EventSetTimer(uint32_t delay, EVENTHANDLERFUNC handler, void* param) {
    uint32_t result = 0;
    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        result = IEvtTimerSet(context, delay, handler, param, nullptr, 0, nullptr);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }

    return result;
}

uint32_t EventSetTimer(uint32_t delay, EVENTHANDLERGUIDFUNC handler, uint64_t guid, void* param) {
    uint32_t result = 0;
    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        result = IEvtTimerSet(context, delay, nullptr, nullptr, handler, guid, param);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }

    return result;
}

void EventKillTimer(uint32_t id, EVENTHANDLERFUNC handler, const char* name) {
    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        IEvtTimerKill(context, id, handler, name);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }
}

void EventSetMouseMode(MOUSEMODE mode, uint32_t holdButton) {
    if (mode >= MOUSE_MODES) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        IEvtInputSetMouseMode(context, mode, holdButton);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }
}

void EventInputGetMousePosition(float* x, float* y) {
    STORM_ASSERT(x);
    STORM_ASSERT(y);

    int32_t findMask;
    EvtContext* context = TSingletonInstanceId<EvtContext, 8>::s_idTable.Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(EventGetCurrentContext())), 0, &findMask, 0, 1);

    if (context) {
        IEvtInputGetMousePosition(x, y);

        if (findMask != -1) {
            TSingletonInstanceId<EvtContext, 8>::s_idTable.Unlock(findMask & 7, findMask >= 8);
        }
    }
}

void EventPostClose() {
    EventPostCloseEx(nullptr);
}

void EventRegister(EVENTID id, EVENTHANDLERFUNC handler) {
    EventRegisterEx(id, handler, nullptr, EVENT_PRIORITY_NORMAL);
}

void EventUnregister(EVENTID id, EVENTHANDLERFUNC handler) {
    EventUnregisterEx(id, handler, nullptr, 0xFFFFFFFF);
}
