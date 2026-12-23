#ifndef ENGINE_SOURCE_STORM_SOURCE_SLOCK_H
#define ENGINE_SOURCE_STORM_SOURCE_SLOCK_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/storm.h"

class CInitCritSect;

class SCritSect {
    public:
    CRITICAL_SECTION m_critsect;
    uint8_t unused_0018[16];

    SCritSect();
    ~SCritSect();
    void Enter();
    void Leave();
};

class SSyncObject {
    public:
    static uint32_t STORMAPI WaitMultiplePtr(uint32_t count, SSyncObject** objects, int32_t waitAll, uint32_t timeout);

    HANDLE m_opaqueData;

    SSyncObject();
    ~SSyncObject();
    void Close();
    int32_t Valid();
    uint32_t Wait(uint32_t timeoutMs);
};

class SEvent : public SSyncObject {
    public:
    SEvent(int32_t manualReset, int32_t initialValue);
    int32_t Reset();
    int32_t Set();
};

class SMutex : public SSyncObject {
    public:
    SMutex();
    void Create(int32_t initialOwner, const char* name);
    int32_t Release();
};

class SSemaphore : public SSyncObject {
    public:
    SSemaphore(int32_t initialCount, int32_t maximumCount);
    int32_t Signal(uint32_t count);
};

struct CDebugLockEntry {
    uint32_t m_time;
    uint32_t m_threadId;
    uint32_t m_next;
    const char* m_fileName;
    uint32_t m_line;
};

class CDebugLock {
    public:
    enum : uint32_t {
        MAX_ENTRIES = 256,
    };

    uint32_t m_entry;
    uint32_t unused_0004;
    CDebugLock* m_next;
};

template <class T>
class TDebugLock : public CDebugLock {
    public:
    static CDebugLockEntry s_entries[CDebugLock::MAX_ENTRIES];
    static uint32_t s_freeEntry;
    static CInitCritSect s_critsect;
    static CDebugLock* s_lockList;

    static void LockEntries();
    static void DumpEntries(CDebugLock* lock);
};

class CDebugSCritSect : public TDebugLock<CDebugSCritSect> {
    public:
    static void DumpAllEntries();
};

class CDebugSRWLock : public TDebugLock<CDebugSRWLock> {
    public:
    static void DumpAllEntries();
};

class SRWLock {
    public:
    struct SUNNLOCK {
        LONG m_state;
        LONG m_event;
    };

    struct SURWLOCK {
        SUNNLOCK m_mutex;
        LONG m_readerEvent;
    };

    static void IInitialize();
    static void IDestroy();
    static void IOsRWLockIncRef();
    static void IOsRWLockDecRef();
    static uint32_t IAllocEvent(uint32_t type);
    static void IFreeEvent(uint32_t event, uint32_t type, int32_t reset);
    static uint32_t IAddWaiter(volatile LONG* waiters, uint32_t type, uint32_t increment);
    static int32_t IRemoveWaiter(volatile LONG* waiters, uint32_t expected, uint32_t type, uint32_t decrement);
    static void SUNNLockEnter(volatile SUNNLOCK* sunnlock);
    static void SUNNLockLeave(volatile SUNNLOCK* sunnlock);
    static void SURWLockInitialize(volatile SURWLOCK* surwlock);
    static void SURWLockDelete(volatile SURWLOCK* surwlock);
    static void SURWLockEnter(volatile SURWLOCK* surwlock, int32_t forwriting);
    static void SURWLockLeave(volatile SURWLOCK* surwlock, int32_t fromwriting);
};

class CSRWLock {
    public:
    SRWLock::SURWLOCK m_opaqueData;
    uint8_t unused_000C[12];

    CSRWLock();
    ~CSRWLock();
    void Enter(int32_t forwriting);
    void Leave(int32_t fromwriting);
};

#endif
