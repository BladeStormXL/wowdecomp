#include <cstdint>
#include <windows.h>
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/threads/Thread.h"
#include "engine/blizzard-core/threads/ThreadLocalStorage.h"

bool System_Thread::AllocateLocalStorage(Blizzard::Thread::TLSSlot* slot, Blizzard::Thread::TLSDestructor destructor) {
    InitThreadSystem();
    slot->m_key = ~TlsAlloc();

    if (~slot->m_key == TLS_OUT_OF_INDEXES) {
        return false;
    }

    slot->m_destructor = destructor;
    Blizzard::Lock::MutexEnter(s_mutex);
    s_slotList[s_slotListUsed++] = slot;
    Blizzard::Lock::MutexLeave(s_mutex);

    return true;
}

void System_Thread::RunTLSDestructors() {
    if (!s_initialized) {
        return;
    }

    Blizzard::Lock::ScopedMutex lock(s_mutex);

    for (uint32_t i = 0; i < s_slotListUsed; i++) {
        Blizzard::Thread::TLSSlot* slot = s_slotList[i];
        Blizzard::Thread::TLSDestructor destructor = slot->m_destructor;

        if (destructor) {
            void* value = TlsGetValue(~slot->m_key);

            if (value) {
                // The slot is emptied first: whoever asks for it after this gets a value of its own and not a dead one.
                TlsSetValue(~slot->m_key, nullptr);
                destructor(value);
            }
        }
    }
}

void* Blizzard::Thread::RegisterLocalStorage(TLSSlot* slot, void* (*constructor)(void*), void* param, TLSDestructor destructor) {
    void* value;

    if (!slot->m_key) {
        if (!System_Thread::AllocateTLSSlot(slot, destructor)) {
            return nullptr;
        }
    } else {
        value = TlsGetValue(~slot->m_key);

        if (value) {
            return value;
        }
    }

    value = constructor(param);
    System_Thread::InternalSetLocalStorage(slot, value);

    return value;
}
