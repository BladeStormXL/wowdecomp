#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_THREAD_THREADLOCALSTORAGE_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_THREAD_THREADLOCALSTORAGE_H

#include <cstdint>

namespace Blizzard {
namespace Thread {

typedef void (*TLSDestructor)(void*);

struct TLSSlot {
    uint32_t m_key;
    TLSDestructor m_destructor;
};

template <class T>
class LocalObject {
    public:
    static void Delete(void* ptr);
    static void* New(void* param);

    TLSSlot m_slot;

    operator T&();
};

void* RegisterLocalStorage(TLSSlot* slot, void* (*constructor)(void*), void* param, TLSDestructor destructor);

}
}

namespace System_Thread {

extern Blizzard::Thread::TLSSlot* s_slotList[128];
extern uint32_t s_slotListUsed;

bool AllocateLocalStorage(Blizzard::Thread::TLSSlot* slot, Blizzard::Thread::TLSDestructor destructor);
bool AllocateTLSSlot(Blizzard::Thread::TLSSlot* slot, Blizzard::Thread::TLSDestructor destructor);
void InternalSetLocalStorage(const Blizzard::Thread::TLSSlot* slot, const void* value);
void RunTLSDestructors();

}

template <class T>
void Blizzard::Thread::LocalObject<T>::Delete(void* ptr) {
    delete static_cast<T*>(ptr);
}

template <class T>
void* Blizzard::Thread::LocalObject<T>::New(void* param) {
    return new T;
}

template <class T>
Blizzard::Thread::LocalObject<T>::operator T&() {
    return *static_cast<T*>(RegisterLocalStorage(&this->m_slot, New, nullptr, Delete));
}

#endif
