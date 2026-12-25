#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include "engine/base/Profile.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/JobThreads.h"
#include "engine/base/Prop.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/event/Event.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"

static const char* const s_asyncQueueNames[3] = { "Disk Queue", "Net Geometry Queue", "Net Texture Queue" };

static uint32_t s_handlerTimeout = 100;

static TSList<CAsyncQueue, TSGetLink<CAsyncQueue> > s_asyncQueueList;

static TSList<CAsyncThread, TSGetLink<CAsyncThread> > s_asyncThreadList;

namespace AsyncFileRead {
    static TSExplicitList<CAsyncObject, offsetof(CAsyncObject, link)> s_asyncFileReadFreeList;
}

static TSExplicitList<CAsyncObject, offsetof(CAsyncObject, link)> s_asyncFileReadPostList;

static int32_t s_userQueueLock;

static void (*s_ingameStartCallback)();

static void (*s_ingameProgressCallback)(float, int32_t);

static int32_t s_progressCount;

static void* s_asyncProgressCallbackParams;

static void (*s_asyncProgressCallback)(float, void*);

static CAsyncObject* s_asyncWaitObject;
/// Read by the threads: see AsyncFileReadIsWaiting.
static std::atomic<uint32_t> s_frameWaits;

static HPROPCONTEXT s_propContext;

static CAsyncQueue* s_asyncQueues[3];

static uint32_t s_threadSleep;

namespace AsyncFileRead {
    static SEvent s_shutdownEvent(1, 0);
}

static TSGrowableArray<void (*)()> s_asyncPollHandlers;

static TSGrowableArray<int32_t (*)()> s_asyncStatusHandlers;

static SCritSect g_queueLock;

/// Raised each time a file that was read, and parsed when it asks for it, is ready for the main thread.
static Signal s_fileRead;

BOOL CAsyncObject::IsPending() const {
    return !this->isCurrent && !this->isRead && !this->isProcessed;
}

void AsyncFileReadSetProgressCallback(void (*callback)(float, void*), void* param) {
    s_asyncProgressCallback = callback;
    s_asyncProgressCallbackParams = param;
}

void AsyncFileReadIngameProgressCallback(void (*startCallback)(), void (*progressCallback)(float, int32_t)) {
    s_ingameStartCallback = startCallback;
    s_ingameProgressCallback = progressCallback;
}

void AsyncFile::EnterQueueLock() {
    s_userQueueLock = 1;
    g_queueLock.Enter();
}

void AsyncFile::LeaveQueueLock() {
    g_queueLock.Leave();
    s_userQueueLock = 0;
}

static void AsyncFileReadUnloadPostList() {
    CAsyncObject* object;

    while ((object = s_asyncFileReadPostList.Head()) != nullptr) {
        object->link.Unlink();

        if (object->userPostUnloadCallback) {
            object->userPostUnloadCallback(object->userArg);
        }
    }
}

int32_t AsyncFileReadPollHandler(const void* data, void* param) {
    PROFILE_ZONE_N("Async file callbacks");
    uint32_t start = OsGetAsyncTimeMs();

    while (true) {
        g_queueLock.Enter();

        CAsyncObject* object = s_asyncFileReadPostList.Head();

        // An object whose bytes a job thread still works on holds back those read after it: the calls come in
        // the order of the reads.
        if (!object || object->isCurrent) {
            g_queueLock.Leave();
            break;
        }

        object->link.Unlink();

        if (object == s_asyncWaitObject) {
            s_asyncWaitObject = nullptr;
        }

        object->isProcessed = 1;
        g_queueLock.Leave();
        STORM_ASSERT(object->userPostloadCallback);
        {
            PROFILE_ZONE_N("Async file postload");
            object->userPostloadCallback(object->userArg);
        }
        s_progressCount--;

        if (OsGetAsyncTimeMs() - start > s_handlerTimeout) {
            break;
        }
    }

    for (uint32_t i = 0; i < s_asyncPollHandlers.Count(); i++) {
        s_asyncPollHandlers[i]();
    }

    return 1;
}

void AsyncFileReadAddPollHandler(void (*handler)()) {
    for (uint32_t i = 0; i < s_asyncPollHandlers.Count(); i++) {
        if (s_asyncPollHandlers[i] == handler) {
            return;
        }
    }

    s_asyncPollHandlers.New(handler);
}

void AsyncFileReadAddStatusHandler(int32_t (*handler)()) {
    for (uint32_t i = 0; i < s_asyncStatusHandlers.Count(); i++) {
        if (s_asyncStatusHandlers[i] == handler) {
            return;
        }
    }

    s_asyncStatusHandlers.New(handler);
}

void AsyncFileReadDestroyObject(CAsyncObject* object) {
    STORM_ASSERT(object);

    g_queueLock.Enter();

    if (object->isCurrent) {
        DebugLog("AsyncFileReadDestroyObject()");
        g_queueLock.Leave();

        s_frameWaits++;

        while (object->isCurrent) {
            s_fileRead.WaitFor(std::chrono::milliseconds(1));
        }

        s_frameWaits--;

        g_queueLock.Enter();
    }

    object->link.Unlink();

    if (object->file) {
        SFileCloseFile(object->file);
    }

    AsyncFileRead::s_asyncFileReadFreeList.LinkToHead(object);
    g_queueLock.Leave();
}

static void DefaultAsyncObjectCleanupCallback(CAsyncObject* object) {
    AsyncFileReadDestroyObject(object);
}

int32_t AsyncFile::Cancel(CAsyncObject* object, void (*callback)(CAsyncObject*)) {
    g_queueLock.Enter();

    if (object->isCurrent) {
        object->userArg = object;
        object->userPostUnloadCallback = reinterpret_cast<CAsyncObject::POST_CALLBACK>(callback ? callback : DefaultAsyncObjectCleanupCallback);
        object->userPostloadCallback = object->userPostUnloadCallback;
        g_queueLock.Leave();

        return 0;
    }

    SFileCloseFile(object->file);
    object->link.Unlink();
    AsyncFileRead::s_asyncFileReadFreeList.LinkToHead(object);
    g_queueLock.Leave();

    return 1;
}

static int32_t NetQueuePromoteLocalFiles(const void* data, void* param) {
    static uint32_t s_lastPromoteTime;

    STORM_ASSERT(SFile::IsStreamingMode());

    uint32_t time = OsGetAsyncTimeMs();

    if (time - s_lastPromoteTime >= 250) {
        s_lastPromoteTime = time;
        g_queueLock.Enter();

        for (int32_t i = 1; i < 3; i++) {
            CAsyncObject* object = s_asyncQueues[i]->readList.Head();

            while (!s_asyncQueues[i]->readList.IsEnd(object)) {
                CAsyncObject* next = s_asyncQueues[i]->readList.RawNext(object);

                if (SFile::FileIsLocal(object->file, 6) == SFILE_LOCAL_YES) {
                    s_asyncQueues[0]->readList.LinkToTail(object);
                    object->queue = s_asyncQueues[0];
                    s_asyncQueues[0]->m_work.Raise();
                }

                object = next;
            }
        }

        g_queueLock.Leave();
    }

    return 1;
}

void AsyncFileReadWaitForRead(uint32_t timeoutMs) {
    // A file at the head that is still being parsed is not ready: its job raises the signal when it is, and the
    // signal stays up until a wait takes it, so a job that ends between this look and the wait is not missed.
    g_queueLock.Enter();
    const CAsyncObject* head = s_asyncFileReadPostList.Head();
    const bool readFileWaits = head && !head->isCurrent;
    g_queueLock.Leave();

    if (!readFileWaits) {
        s_fileRead.WaitFor(std::chrono::milliseconds(timeoutMs));
    }
}

void AsyncFileReadWait(CAsyncObject* object) {
    static int32_t s_waiting;

    STORM_ASSERT(object);

    // Nothing to wait for. A callback that waits for its own file comes here, inside another wait or not.
    g_queueLock.Enter();
    const bool isProcessed = object->isProcessed;
    g_queueLock.Leave();

    if (isProcessed) {
        return;
    }

    if (s_waiting) {
        SErrDisplayAppFatal("AsyncFileReadWait(): s_waiting != FALSE");
    }

    s_waiting++;
    s_frameWaits++;
    g_queueLock.Enter();
    STORM_ASSERT(s_asyncWaitObject == nullptr);
    s_asyncWaitObject = object;

    if (!object->isCurrent && !object->isRead) {
        STORM_ASSERT(object->queue);
        object->link.Unlink();
        object->queue->readList.LinkToHead(object);
    }

    g_queueLock.Leave();

    if (SFile::IsStreamingMode()) {
        SFile::SetFilePriority(object->file, 1, 0);
    }

    char name[256];
    SFile::GetActualFileName(object->file, name, sizeof(name));
    DebugLog("AsyncFileReadWait():%s\n", name);

    if (s_ingameStartCallback) {
        s_ingameStartCallback();
    }

    do {
        if (s_ingameProgressCallback) {
            s_ingameProgressCallback(0.0f, 0);
        }

        AsyncFileReadPollHandler(nullptr, nullptr);

        if (!s_asyncWaitObject) {
            break;
        }

        AsyncFileReadWaitForRead(1);
    } while (true);

    s_frameWaits--;
    s_waiting--;
}

bool AsyncFileReadIsWaiting() {
    return s_frameWaits != 0;
}

CAsyncObject* AsyncFileReadAllocObject() {
    g_queueLock.Enter();

    CAsyncObject* object = AsyncFileRead::s_asyncFileReadFreeList.Head();

    if (!object) {
        object = AsyncFileRead::s_asyncFileReadFreeList.NewNode(TSLIST_LINK_AFTER, 0, 0);
    }

    object->link.Unlink();
    g_queueLock.Leave();

    object->file = nullptr;
    object->buffer = nullptr;
    object->size = 0;
    object->userArg = nullptr;
    object->userPostloadCallback = nullptr;
    object->userPostUnloadCallback = nullptr;
    object->userParseCallback = nullptr;
    object->userParseArg = nullptr;
    object->queue = nullptr;
    object->isProcessed = 0;
    object->isRead = 0;
    object->isCurrent = 0;
    object->m_char24 = 0;
    object->m_char25 = 0;
    object->readFailed = 0;
    object->queuedFrame = 0;
    object->priority = 126;

    return object;
}

CAsyncQueue::~CAsyncQueue() = default;

void AsyncFileReadLinkObject(CAsyncObject* object, int32_t urgent) {
    if (!object->queue) {
        return;
    }

    object->queue->m_work.Raise();

    STORM_ASSERT(!object->isRead);
    STORM_ASSERT(!object->isCurrent);
    STORM_ASSERT(!object->isProcessed);

    object->link.Unlink();

    for (CAsyncObject* other = object->queue->readList.Head(); !object->queue->readList.IsEnd(other); other = object->queue->readList.RawNext(other)) {
        if (object->priority <= other->priority && (urgent || object->priority != other->priority)) {
            object->queue->readList.LinkNode(object, TSLIST_LINK_BEFORE, other);
            object->m_char25 = 0;
            return;
        }
    }

    object->queue->readList.LinkToTail(object);
    object->m_char25 = 0;
}

static void AsyncFileReadLinkStaleObject(CAsyncObject* object, int32_t urgent) {
    object->link.Unlink();

    for (CAsyncObject* other = object->queue->m_staleList.Head(); !object->queue->m_staleList.IsEnd(other); other = object->queue->m_staleList.RawNext(other)) {
        if (object->priority <= other->priority && (urgent || object->priority != other->priority)) {
            object->queue->m_staleList.LinkNode(object, TSLIST_LINK_BEFORE, other);
            object->m_char25 = 1;
            return;
        }
    }

    object->queue->m_staleList.LinkToTail(object);
    object->m_char25 = 1;
}

static uint32_t STORMAPI AsyncFileReadThread(void* param) {
    CAsyncThread* thread = static_cast<CAsyncThread*>(param);
    CAsyncQueue* queue = thread->queue;
    PropSelectContext(s_propContext);

    while (AsyncFileRead::s_shutdownEvent.Wait(0)) {
        uint32_t count = 0;

        while (true) {
            g_queueLock.Enter();

            CAsyncObject* object = queue->readList.Head();

            if (object) {
                if (queue->m_frameLimited && g_theGxDevicePtr->m_frameCount - object->queuedFrame > 3) {
                    AsyncFileReadLinkStaleObject(object, 1);
                    g_queueLock.Leave();
                    continue;
                }
            } else {
                object = queue->m_staleList.Head();

                if (!object) {
                    break;
                }
            }

            object->link.Unlink();
            STORM_ASSERT(!thread->currentObject);
            STORM_ASSERT(!object->isCurrent);
            STORM_ASSERT(object->queue == queue);
            object->queue = nullptr;
            object->isCurrent = 1;
            thread->currentObject = object;
            g_queueLock.Leave();

            STORM_ASSERT(!object->isRead);
            STORM_ASSERT(!object->isProcessed);
            STORM_ASSERT(object->file);
            STORM_ASSERT(object->buffer);
            STORM_ASSERT(object->size);
            STORM_ASSERT(object->userPostloadCallback);

            for (int32_t retries = 10; retries; ) {
                if (SFile::IsStreamingMode() && object->file->m_type) {
                    SFile::MakeFileLocal(object->file, (object->priority > 127) + 1, true);
                }

                if (SFileReadFile(object->file, object->buffer, object->size, nullptr, nullptr, 0)) {
                    break;
                }

                if (!--retries) {
                    char name[512];
                    SFile::GetActualFileName(object->file, name, sizeof(name));
                    char error[512];
                    SErrGetErrorStr(SErrGetLastError(), error, sizeof(error));
                    DebugLog("AsyncFileReadThread() failed reading %s: %s", name, error);

                    // Who asked for the file must not take what the buffer held before for the file.
                    memset(object->buffer, 0, object->size);
                    object->readFailed = 1;
                }
            }

            g_queueLock.Enter();
            s_asyncFileReadPostList.LinkToTail(object);
            thread->currentObject = nullptr;

            if (object->userParseCallback) {
                // The object stays current, so that it is neither taken nor freed, until the job has run. What the
                // job is given was copied here: a cancelled read changes the other fields.
                const CAsyncObject::POST_CALLBACK parse = object->userParseCallback;
                void* const parseArg = object->userParseArg;
                g_queueLock.Leave();

                JobThreads::Run([object, parse, parseArg] {
                    parse(parseArg);
                    g_queueLock.Enter();
                    object->isCurrent = 0;
                    object->isRead = 1;
                    g_queueLock.Leave();
                    s_fileRead.Raise();
                });
            } else {
                object->isCurrent = 0;
                object->isRead = 1;
                g_queueLock.Leave();
                s_fileRead.Raise();
            }

            if (s_threadSleep && ++count == s_threadSleep) {
                OsSleep(1);
                count = 0;
            }
        }

        g_queueLock.Leave();
        queue->m_work.Wait();
    }

    return 0;
}

static CAsyncQueue* AsyncFileReadCreateQueue() {
    return s_asyncQueueList.NewNode(TSLIST_LINK_BEFORE, 0, 0);
}

static void AsyncFileReadCreateThread(CAsyncQueue* queue, const char* name) {
    CAsyncThread* thread = s_asyncThreadList.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    thread->queue = queue;
    thread->currentObject = nullptr;
    SThread::Create(AsyncFileReadThread, thread, thread->thread, const_cast<char*>(name), 0);
}

void AsyncFileReadInitialize(uint32_t threadSleep, uint32_t handlerTimeout) {
    s_threadSleep = threadSleep;
    s_handlerTimeout = handlerTimeout;

    if (threadSleep > 100) {
        s_threadSleep = 100;
    }

    if (handlerTimeout < 20) {
        s_handlerTimeout = 20;
    }

    EventRegisterEx(EVENT_ID_POLL, AsyncFileReadPollHandler, nullptr, EVENT_PRIORITY_NORMAL);

    if (SFile::IsStreamingMode()) {
        EventRegisterEx(EVENT_ID_IDLE, NetQueuePromoteLocalFiles, nullptr, EVENT_PRIORITY_BELOW_NORMAL);
    }

    s_asyncWaitObject = nullptr;
    s_asyncProgressCallback = nullptr;
    s_asyncProgressCallbackParams = nullptr;
    s_ingameProgressCallback = nullptr;
    s_ingameStartCallback = nullptr;
    s_propContext = PropGetSelectedContext();
    AsyncFileRead::s_shutdownEvent.Reset();

    int32_t queues = SFile::IsStreamingMode() ? 3 : 1;

    for (int32_t i = 0; i < queues; i++) {
        s_asyncQueues[i] = AsyncFileReadCreateQueue();
        AsyncFileReadCreateThread(s_asyncQueues[i], s_asyncQueueNames[i]);
    }

    if (SFile::IsStreamingMode()) {
        s_asyncQueues[2]->m_frameLimited = 1;
    }

    s_userQueueLock = 0;
}

void AsyncFileReadObject(CAsyncObject* object, int32_t urgent) {
    STORM_ASSERT(object);
    STORM_ASSERT(!object->isRead);
    STORM_ASSERT(!object->queue);
    STORM_ASSERT(!object->isCurrent);
    STORM_ASSERT(!object->isProcessed);
    STORM_ASSERT(object->file);
    STORM_ASSERT(object->buffer);
    STORM_ASSERT(object->size);
    STORM_ASSERT(object->userPostloadCallback);

    CAsyncQueue* queue = s_asyncQueues[0];

    if (SFile::IsStreamingMode()) {
        int32_t local = SFile::FileIsLocal(object->file, 6);

        if (local == SFILE_LOCAL_NO || local == SFILE_LOCAL_PARTIAL) {
            object->m_char24 = 1;
            queue = object->priority > 127 ? s_asyncQueues[2] : s_asyncQueues[1];
        }
    }

    STORM_ASSERT(queue);
    g_queueLock.Enter();
    object->queue = queue;

    if (object == s_asyncWaitObject) {
        object->priority = object->priority > 127 ? 128 : 0;
        object->queuedFrame = g_theGxDevicePtr->m_frameCount;
        queue->readList.LinkToHead(object);
        object->m_char25 = 0;
    } else if (queue->m_frameLimited) {
        AsyncFileReadLinkStaleObject(object, urgent);
    } else {
        AsyncFileReadLinkObject(object, urgent);
    }

    g_queueLock.Leave();
    queue->m_work.Raise();

    if (SFile::IsStreamingMode()) {
        SFile::SetFilePriority(object->file, 0, 0);
    }
}

void AsyncFileReadIncreasePriority(CAsyncObject* object) {
    STORM_ASSERT(s_userQueueLock);
    object->queuedFrame = g_theGxDevicePtr->m_frameCount;

    if (object->m_char25) {
        AsyncFileReadLinkObject(object, 1);
    }
}

void AsyncFileReadDestroy() {
    for (CAsyncThread* thread = s_asyncThreadList.Head(); !s_asyncThreadList.IsEnd(thread); thread = s_asyncThreadList.RawNext(thread)) {
        AsyncFileRead::s_shutdownEvent.Set();
        thread->queue->m_work.Raise();
        thread->thread.Wait(0xFFFFFFFF);
    }

    JobThreads::Stop();

    AsyncFileReadUnloadPostList();
    AsyncFileRead::s_asyncFileReadFreeList.Clear();

#if defined(WOWDECOMP_ASSERTIONS)
    for (CAsyncQueue* queue = s_asyncQueueList.Head(); !s_asyncQueueList.IsEnd(queue); queue = s_asyncQueueList.RawNext(queue)) {
        STORM_ASSERT(queue->readList.Head() == nullptr);
    }
#endif

    s_asyncQueueList.Clear();
    s_asyncQueues[0] = nullptr;
    s_asyncQueues[1] = nullptr;
    s_asyncQueues[2] = nullptr;

#if defined(WOWDECOMP_ASSERTIONS)
    for (CAsyncThread* thread = s_asyncThreadList.Head(); !s_asyncThreadList.IsEnd(thread); thread = s_asyncThreadList.RawNext(thread)) {
        STORM_ASSERT(thread->currentObject == nullptr);
    }
#endif

    s_asyncThreadList.Clear();
    s_asyncPollHandlers.SetCount(0);
    s_asyncStatusHandlers.SetCount(0);
    s_asyncProgressCallback = nullptr;
    s_asyncProgressCallbackParams = nullptr;
    s_ingameProgressCallback = nullptr;
    s_ingameStartCallback = nullptr;

    if (SFile::IsStreamingMode()) {
        EventUnregisterEx(EVENT_ID_IDLE, NetQueuePromoteLocalFiles, nullptr, 2);
    }

    EventUnregisterEx(EVENT_ID_POLL, AsyncFileReadPollHandler, nullptr, 0xFFFFFFFF);
}

bool AsyncFileReadIsReading() {
    g_queueLock.Enter();

    bool reading = false;

    for (CAsyncThread* thread = s_asyncThreadList.Head(); !s_asyncThreadList.IsEnd(thread); thread = s_asyncThreadList.RawNext(thread)) {
        if (thread->currentObject) {
            reading = true;
        }
    }

    for (CAsyncQueue* queue = s_asyncQueueList.Head(); !s_asyncQueueList.IsEnd(queue); queue = s_asyncQueueList.RawNext(queue)) {
        if (queue->readList.Head()) {
            reading = true;
        }
    }

    if (s_asyncFileReadPostList.Head()) {
        reading = true;
    }

    g_queueLock.Leave();

    return reading;
}

// How many files wait for their turn to be read.
static int32_t AsyncFileReadWaitingCount() {
    int32_t count = 0;

    for (uint32_t i = 0; i < s_asyncStatusHandlers.Count(); i++) {
        count += s_asyncStatusHandlers[i]();
    }

    return count;
}

// True while there is something to wait for. When every read under way was cancelled, the files that waited for their
// turn are started here; if none of them starts, waiting longer would change nothing.
static bool AsyncFileReadKeepWaiting() {
    if (AsyncFileReadIsReading()) {
        return true;
    }

    if (AsyncFileReadWaitingCount() <= 0) {
        return false;
    }

    AsyncFileReadPollHandler(nullptr, nullptr);
    return AsyncFileReadIsReading();
}

void AsyncFileReadWaitAll() {
    DebugLog("AsyncFileReadWaitAll() Enter\n");

    const int32_t total = AsyncFileReadWaitingCount();
    s_progressCount = total;

    while (AsyncFileReadKeepWaiting()) {
        AsyncFileReadPollHandler(nullptr, nullptr);

        if (s_asyncProgressCallback) {
            float progress = 1.0f;

            if (total) {
                progress = static_cast<float>(total - s_progressCount) / total;

                if (progress < 0.0f) {
                    progress = 0.0f;
                } else if (progress > 1.0f) {
                    progress = 1.0f;
                }
            }

            s_asyncProgressCallback(progress, s_asyncProgressCallbackParams);
        }

        // The poll above may have handed over the last file: nothing is waited for then.
        if (AsyncFileReadIsReading()) {
            AsyncFileReadWaitForRead(1);
        }
    }

    s_asyncProgressCallback = nullptr;
    DebugLog("AsyncFileReadWaitAll() Leave\n");
}
