#include <cstdint>
#include <windows.h>
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/threads/Thread.h"
#include "engine/blizzard-core/threads/ThreadLocalStorage.h"

static System_Thread::UsingThreadLocalStorage s_usingThreadLocalStorage;

Blizzard::Thread::TLSSlot* System_Thread::s_slotList[128];

uint32_t System_Thread::s_slotListUsed;

System_Thread::UsingThreadLocalStorage::UsingThreadLocalStorage() : Blizzard::Using::Use("Blizzard::ThreadLocalStorage") {
    System_Using::Intern(this->m_name)->shutdownproc = System_Thread::ShutdownThreadLocalStorage;
}
