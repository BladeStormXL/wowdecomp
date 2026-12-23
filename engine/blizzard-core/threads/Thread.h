#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_THREAD_THREAD_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_THREAD_THREAD_H

#include <cstdint>
#include <functional>
#include <set>
#include <vector>
#include <windows.h>
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/memory/AllocSTL.h"
#include "engine/blizzard-core/threads/ThreadLocalStorage.h"
#include "engine/blizzard-core/system/Using.h"

namespace System_Thread {

class ThreadWorker;

}

namespace Blizzard {
namespace Thread {

class ThreadPoolRecord;

// ThreadRecord::m_state (names inferred). A thread created with flag 1 starts
// SUSPENDED and its entry point waits until the state leaves 0; IsRunning is
// any state >= 0.
enum THREAD_STATE : int32_t {
    THREAD_STATE_FINISHED = -1,
    THREAD_STATE_SUSPENDED = 0,
    THREAD_STATE_RUNNING = 1,
};

struct ThreadRecord {
    HANDLE m_handle;
    uint32_t m_threadId;
    void* m_param;
    uint32_t (*m_function)(void*);
    volatile int32_t m_state; // THREAD_STATE
    Blizzard::Lock::Atomic m_refCount;
    uint32_t m_result;
    System_Thread::ThreadWorker* m_worker;
    uint8_t unused_0020[16];
    char m_name[8];
};

class ThreadPoolRecord {
    public:
    uint32_t m_count;
    uint32_t m_maxWorkers;
    Blizzard::Lock::RMutex m_mutex;
    std::vector<System_Thread::ThreadWorker*> m_idle;
    std::vector<System_Thread::ThreadWorker*> m_workers;

    ThreadPoolRecord(uint32_t count, uint32_t maxWorkers, int64_t unk);
    ~ThreadPoolRecord();
    System_Thread::ThreadWorker* GetWorker(int32_t flags, int32_t stackSize);
};

bool Close(ThreadRecord* thread);
bool Create(uint32_t (*function)(void*), void* param, ThreadRecord** thread, const char* name, int32_t flags, int32_t stackSize);
bool CreateDetached(uint32_t (*function)(void*), void* param, const char* name);
bool CreateDetachedFromPool(ThreadPoolRecord* pool, uint32_t (*function)(void*), void* param, int32_t flags, int32_t stackSize);
bool CreateFromPool(ThreadPoolRecord* pool, uint32_t (*function)(void*), void* param, ThreadRecord** thread, int32_t flags, int32_t stackSize);
bool IsRunning(ThreadRecord* thread);
bool Sleep(uint32_t milliseconds);
bool WaitForever(ThreadRecord* thread);

}
}

namespace System_Thread {

class ThreadWorker {
    public:
    static uint32_t Executive(void* param);

    Blizzard::Thread::ThreadRecord* m_thread;
    Blizzard::Thread::ThreadPoolRecord* m_pool;
    Blizzard::Lock::EventObject m_wakeEvent;
    Blizzard::Lock::EventObject m_readyEvent;
    Blizzard::Thread::ThreadRecord* m_task;
    uint32_t (*m_taskFunction)(void*);
    void* m_taskParam;
    int32_t m_priority;
    int32_t m_affinity;

    ThreadWorker();
    ~ThreadWorker();
    bool Start(Blizzard::Thread::ThreadPoolRecord* pool, int32_t flags, int32_t stackSize);
};

class UsingThread : public Blizzard::Using::Use {
    public:
    UsingThread();
};

class UsingThreadLocalStorage : public Blizzard::Using::Use {
    public:
    UsingThreadLocalStorage();
};

struct ExternalTLSRecord {
    HANDLE m_thread;
    HANDLE m_event;
    HANDLE m_watcher;
    uint32_t m_threadId;
    void* m_value;
    Blizzard::Thread::TLSDestructor m_destructor;
};

extern bool s_initialized;
extern Blizzard::Lock::Mutex s_mutex;
extern Blizzard::Lock::Mutex s_registryMutex;
extern Blizzard::Thread::TLSSlot s_threadRecordTLS;
extern Blizzard::Thread::TLSSlot s_stackTraceEntryPointTLS;
extern Blizzard::Thread::ThreadRecord* s_mainThread;
extern std::set<Blizzard::Thread::ThreadRecord*, std::less<Blizzard::Thread::ThreadRecord*>, Blizzard::Memory::AllocSTL_raw<Blizzard::Thread::ThreadRecord*>>* s_ThreadRegistry;
extern int32_t s_DefaultStackSize;
extern ExternalTLSRecord s_externalTLS[32];
extern int32_t s_externalTLSCount;
extern Blizzard::Thread::ThreadPoolRecord* s_defaultPool;

void AddToRegistry(Blizzard::Thread::ThreadRecord* thread);
bool CreateDefaultPool();
uint32_t ExternalTLSWatcher(void* param);
bool GetPriorityLevel(Blizzard::Thread::ThreadRecord* thread, int32_t* level);
Blizzard::Thread::ThreadRecord* GetThreadRecord();
void InitMainThread();
void InitStackTraceEntryPoint();
void InitThreadSystem();
Blizzard::Thread::ThreadRecord* NewThread(uint32_t (*function)(void*), void* param, const char* name);
void RegisterExternalTLSDestructor(void* value, Blizzard::Thread::TLSDestructor destructor);
void RemoveFromRegistry(Blizzard::Thread::ThreadRecord* thread);
void RunExternalTLSDestructors(HANDLE thread);
bool SetPriorityLevel(Blizzard::Thread::ThreadRecord* thread, int32_t level);
void SetStackTraceEntryPoint(void* entryPoint);
void ShutdownThreadLocalStorage();
void ShutdownThreadSystem();
uint32_t __stdcall ThreadStarter(void* param);

}

#endif
