#include <cstdint>
#include <windows.h>
#include "engine/platform/OsCall.h"
#include "engine/platform/Tls.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SThread.h"

static TSList<OsCallThread, TSGetLink<OsCallThread> > s_threadList;

static TSList<OsCallContext, TSGetLink<OsCallContext> > s_contextList;

static uint32_t s_tlsIndex;

static int32_t s_threadCount;

static CInitCritSect s_critsect;

void OsCallSetContext(void* context) {
    if (!s_threadCount || !context) {
        return;
    }

    OsCallContext* contextData = static_cast<OsCallContext*>(context);
    OsCallThread* threadData = static_cast<OsCallThread*>(OsTlsGetValue(s_tlsIndex));

    if (!threadData) {
        return;
    }

    STORM_ASSERT(contextData->m_threadData == 0);
    STORM_ASSERT(threadData->m_contextData == 0);

    s_critsect.Enter();
    contextData->m_threadData = threadData;
    threadData->m_contextData = contextData;
    s_critsect.Leave();
}

void OsCallResetContext(void* context) {
    if (!s_threadCount || !context) {
        return;
    }

    OsCallContext* contextData = static_cast<OsCallContext*>(context);
    OsCallThread* threadData = static_cast<OsCallThread*>(OsTlsGetValue(s_tlsIndex));

    if (!threadData) {
        return;
    }

    if (threadData->m_contextData || contextData->m_threadData) {
        STORM_ASSERT(threadData->m_contextData == contextData);
        STORM_ASSERT(contextData->m_threadData == threadData);
        s_critsect.Enter();
        threadData->m_contextData = nullptr;
        contextData->m_threadData = nullptr;
        s_critsect.Leave();
    }
}

OsCallContext::~OsCallContext() = default;

void OsCallDestroy() {
    s_critsect.Enter();

    if (s_threadCount) {
        OsCallThread* thread = static_cast<OsCallThread*>(OsTlsGetValue(s_tlsIndex));

        if (thread) {
            OsTlsSetValue(s_tlsIndex, nullptr);

            if (thread->m_contextData) {
                thread->m_contextData->m_threadData = nullptr;
            }

            CloseHandle(thread->m_threadHandle);
            delete thread;
        }
    }

    if (--s_threadCount == 0) {
        OsTlsFree(s_tlsIndex);
    }

    s_critsect.Leave();
}

void OsCallInitialize(const char* name) {
    s_critsect.Enter();

    if (s_threadCount++ == 0) {
        s_tlsIndex = OsTlsAlloc();
    }

    OsCallThread* oldThread = static_cast<OsCallThread*>(OsTlsGetValue(s_tlsIndex));

    if (oldThread) {
        delete oldThread;
    }

    OsCallThread* thread = new (SMemAlloc(sizeof(OsCallThread), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY)) OsCallThread;
    thread->m_threadId = GetCurrentThreadId();
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &thread->m_threadHandle, 0, FALSE, DUPLICATE_SAME_ACCESS);
    SStrPrintf(thread->m_name, sizeof(thread->m_name), "%s [%u]", name, thread->m_threadId);

    OsTlsSetValue(s_tlsIndex, thread);
    s_threadList.LinkToTail(thread);

    s_critsect.Leave();
}

void* OsCallInitializeContext(const char* name) {
    OsCallContext* context = new (SMemAlloc(sizeof(OsCallContext), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY)) OsCallContext;
    SStrCopy(context->m_name, name, sizeof(context->m_name));
    context->unused_000C = -1;

    s_critsect.Enter();
    s_contextList.LinkToTail(context);
    s_critsect.Leave();

    return context;
}

void OsCallDestroyContext(void* context) {
    if (!context) {
        return;
    }

    s_critsect.Enter();

    OsCallThread* thread = static_cast<OsCallContext*>(context)->m_threadData;

    if (thread) {
        thread->m_contextData = nullptr;
    }

    delete static_cast<OsCallContext*>(context);

    s_critsect.Leave();
}
