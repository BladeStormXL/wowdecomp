#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <process.h>
#include <windows.h>
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/text/String.h"
#include "engine/blizzard-core/threads/Thread.h"
#include "engine/blizzard-core/threads/ThreadLocalStorage.h"

bool System_Thread::s_initialized;

Blizzard::Lock::Mutex System_Thread::s_mutex;

Blizzard::Lock::Mutex System_Thread::s_registryMutex;

Blizzard::Thread::TLSSlot System_Thread::s_threadRecordTLS;

Blizzard::Thread::TLSSlot System_Thread::s_stackTraceEntryPointTLS;

Blizzard::Thread::ThreadRecord* System_Thread::s_mainThread;

std::set<Blizzard::Thread::ThreadRecord*, std::less<Blizzard::Thread::ThreadRecord*>, Blizzard::Memory::AllocSTL_raw<Blizzard::Thread::ThreadRecord*>>* System_Thread::s_ThreadRegistry;

int32_t System_Thread::s_DefaultStackSize;

/**
 * A thread the client did not start through Blizzard::Thread. Nobody calls the destructors of its slots for it, so this
 * object of the thread itself does when the thread ends.
 */
struct ForeignThread {
    bool m_holdsValues = false;

    ~ForeignThread() {
        if (m_holdsValues) {
            System_Thread::RunForeignTLSDestructors();
        }
    }
};

static thread_local ForeignThread t_foreignThread;

// Set once, under s_mutex, before the memory the values live in is given back: a thread that ends later leaves its own.
static bool s_foreignValuesLeft;

bool Blizzard::Thread::Sleep(uint32_t milliseconds) {
    ::Sleep(milliseconds);
    return true;
}

bool Blizzard::Thread::IsRunning(ThreadRecord* thread) {
    return thread->m_state >= 0;
}

bool System_Thread::SetPriorityLevel(Blizzard::Thread::ThreadRecord* thread, int32_t level) {
    switch (level) {
        case 0:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_IDLE) != 0;
        case 1:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_LOWEST) != 0;
        case 2:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_BELOW_NORMAL) != 0;
        case 3:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_NORMAL) != 0;
        case 4:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_ABOVE_NORMAL) != 0;
        case 5:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_HIGHEST) != 0;
        case 6:
            return SetThreadPriority(thread->m_handle, THREAD_PRIORITY_TIME_CRITICAL) != 0;
        default:
            return false;
    }
}

bool System_Thread::GetPriorityLevel(Blizzard::Thread::ThreadRecord* thread, int32_t* level) {
    switch (GetThreadPriority(thread->m_handle)) {
        case THREAD_PRIORITY_IDLE:
            *level = 0;
            return true;
        case THREAD_PRIORITY_LOWEST:
            *level = 1;
            return true;
        case THREAD_PRIORITY_BELOW_NORMAL:
            *level = 2;
            return true;
        case THREAD_PRIORITY_NORMAL:
            *level = 3;
            return true;
        case THREAD_PRIORITY_ABOVE_NORMAL:
            *level = 4;
            return true;
        case THREAD_PRIORITY_HIGHEST:
            *level = 5;
            return true;
        case THREAD_PRIORITY_TIME_CRITICAL:
            *level = 6;
            return true;
        default:
            return false;
    }
}

void System_Thread::ShutdownThreadLocalStorage() {
    if (!s_initialized) {
        return;
    }

    Blizzard::Lock::ScopedMutex lock(s_mutex);
    s_foreignValuesLeft = true;
}

void System_Thread::RunForeignTLSDestructors() {
    Blizzard::Lock::ScopedMutex lock(s_mutex);

    if (!s_foreignValuesLeft) {
        RunTLSDestructors();
    }
}

void System_Thread::AddToRegistry(Blizzard::Thread::ThreadRecord* thread) {
    Blizzard::Lock::ScopedMutex lock(s_registryMutex);

    if (!s_ThreadRegistry) {
        s_ThreadRegistry = new std::set<Blizzard::Thread::ThreadRecord*, std::less<Blizzard::Thread::ThreadRecord*>, Blizzard::Memory::AllocSTL_raw<Blizzard::Thread::ThreadRecord*>>();
    }

    s_ThreadRegistry->insert(thread);
}

Blizzard::Thread::ThreadRecord* System_Thread::NewThread(uint32_t (*function)(void*), void* param, const char* name) {
    if (!name) {
        name = "";
    }

    uint32_t length = static_cast<uint32_t>(strlen(name));
    Blizzard::Thread::ThreadRecord* thread = static_cast<Blizzard::Thread::ThreadRecord*>(malloc(sizeof(Blizzard::Thread::ThreadRecord) + length + 1));
    memset(thread, 0, sizeof(Blizzard::Thread::ThreadRecord));
    thread->m_param = param;
    thread->m_function = function;
    thread->m_state = Blizzard::Thread::THREAD_STATE_SUSPENDED;
    thread->m_refCount.m_value = 2;
    Blizzard::String::Copy(thread->m_name, name, length + 1);
    AddToRegistry(thread);

    return thread;
}

void System_Thread::RemoveFromRegistry(Blizzard::Thread::ThreadRecord* thread) {
    Blizzard::Lock::ScopedMutex lock(s_registryMutex);
    s_ThreadRegistry->erase(thread);

    if (s_ThreadRegistry->empty()) {
        delete s_ThreadRegistry;
        s_ThreadRegistry = nullptr;
    }
}

void System_Thread::InitMainThread() {
    s_mainThread = NewThread(nullptr, nullptr, nullptr);
    InternalSetLocalStorage(&s_threadRecordTLS, s_mainThread);
    s_mainThread->m_state = Blizzard::Thread::THREAD_STATE_RUNNING;
    s_mainThread->m_refCount.m_value = 1;
}

void System_Thread::InitThreadSystem() {
    if (s_initialized) {
        return;
    }

    s_initialized = true;
    Blizzard::Lock::MutexCreate(s_mutex);
    Blizzard::Lock::MutexCreate(s_registryMutex);
    AllocateLocalStorage(&s_threadRecordTLS, nullptr);
    AllocateLocalStorage(&s_stackTraceEntryPointTLS, nullptr);
    InitMainThread();
}

void System_Thread::SetStackTraceEntryPoint(void* entryPoint) {
    InitThreadSystem();
    InternalSetLocalStorage(&s_stackTraceEntryPointTLS, entryPoint);
}

Blizzard::Thread::ThreadRecord* System_Thread::GetThreadRecord() {
    InitThreadSystem();

    return static_cast<Blizzard::Thread::ThreadRecord*>(TlsGetValue(~s_threadRecordTLS.m_key));
}

bool System_Thread::AllocateTLSSlot(Blizzard::Thread::TLSSlot* slot, Blizzard::Thread::TLSDestructor destructor) {
    InitThreadSystem();
    Blizzard::Lock::ScopedMutex lock(s_mutex);

    return slot->m_key || AllocateLocalStorage(slot, destructor);
}

void System_Thread::InitStackTraceEntryPoint() {
    void* entryPoint;

    if (RtlCaptureStackBackTrace(2, 1, &entryPoint, nullptr) == 1) {
        SetStackTraceEntryPoint(entryPoint);
    }
}

uint32_t __stdcall System_Thread::ThreadStarter(void* param) {
    Blizzard::Thread::ThreadRecord* thread = static_cast<Blizzard::Thread::ThreadRecord*>(param);

    InternalSetLocalStorage(&s_threadRecordTLS, thread);
    InitStackTraceEntryPoint();

    while (thread->m_state == Blizzard::Thread::THREAD_STATE_SUSPENDED) {
        Sleep(1);
    }

    uint32_t result = thread->m_function(thread->m_param);
    thread->m_result = result;
    RunTLSDestructors();
    thread->m_state = Blizzard::Thread::THREAD_STATE_FINISHED;
    Blizzard::Thread::Close(thread);

    return result;
}

bool Blizzard::Thread::Create(uint32_t (*function)(void*), void* param, ThreadRecord** thread, const char* name, int32_t flags, int32_t stackSize) {
    System_Thread::InitThreadSystem();
    ThreadRecord* record = System_Thread::NewThread(function, param, name);
    *thread = record;

    uint32_t initFlags = (flags & 1) ? CREATE_SUSPENDED : 0;

    if (!stackSize) {
        stackSize = System_Thread::s_DefaultStackSize;
    }

    if (stackSize > 0) {
        initFlags |= STACK_SIZE_PARAM_IS_A_RESERVATION;
    }

    record->m_handle = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, stackSize, System_Thread::ThreadStarter, record, initFlags, &record->m_threadId));
    (*thread)->m_state = (flags & 1) == 0;

    return true;
}

void System_Thread::InternalSetLocalStorage(const Blizzard::Thread::TLSSlot* slot, const void* value) {
    TlsSetValue(~slot->m_key, const_cast<void*>(value));

    if (slot->m_destructor && value && !GetThreadRecord()) {
        t_foreignThread.m_holdsValues = true;
    }
}
