#ifndef ENGINE_SOURCE_SERVICES_ASYNCFILE_H
#define ENGINE_SOURCE_SERVICES_ASYNCFILE_H

#include <cstddef>
#include <cstdint>
#include "engine/base/Signal.h"
#include "engine/services/Types.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SThread.h"

class CAsyncQueue : public TSLinkedNode<CAsyncQueue> {
    public:
    /* 0008 */ TSExplicitList<CAsyncObject, offsetof(CAsyncObject, link)> readList;
    /* 0014 */ TSExplicitList<CAsyncObject, offsetof(CAsyncObject, link)> m_staleList;
    /* 0020 */ int32_t m_frameLimited;
    /// Raised when an object joins one of the lists, and to stop the thread.
    Signal m_work;

    ~CAsyncQueue();
};

class CAsyncThread : public TSLinkedNode<CAsyncThread> {
    public:
    /* 0008 */ SThread thread;
    /* 000C */ CAsyncQueue* queue;
    /* 0010 */ CAsyncObject* currentObject;
};

class AsyncFile {
    public:
    static int32_t Cancel(CAsyncObject* object, void (*callback)(CAsyncObject*));
    static void EnterQueueLock();
    static void LeaveQueueLock();
};

void AsyncFileReadAddPollHandler(void (*handler)());
void AsyncFileReadAddStatusHandler(int32_t (*handler)());
CAsyncObject* AsyncFileReadAllocObject();
void AsyncFileReadDestroy();
void AsyncFileReadDestroyObject(CAsyncObject* object);
void AsyncFileReadIncreasePriority(CAsyncObject* object);
void AsyncFileReadIngameProgressCallback(void (*startCallback)(), void (*progressCallback)(float, int32_t));
void AsyncFileReadInitialize(uint32_t threadSleep, uint32_t handlerTimeout);
bool AsyncFileReadIsReading();
void AsyncFileReadLinkObject(CAsyncObject* object, int32_t urgent);
void AsyncFileReadObject(CAsyncObject* object, int32_t urgent);
int32_t AsyncFileReadPollHandler(const void* data, void* param);
void AsyncFileReadSetProgressCallback(void (*callback)(float, void*), void* param);
void AsyncFileReadWait(CAsyncObject* object);
/**
 * Waits until the disk thread has read one more file, for as long as timeoutMs at most. Returns at once when a read file
 * still waits for its callback.
 */
void AsyncFileReadWaitForRead(uint32_t timeoutMs);
void AsyncFileReadWaitAll();

#endif
