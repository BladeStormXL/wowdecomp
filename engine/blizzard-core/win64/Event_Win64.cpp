#include <cstdint>
#include <windows.h>
#include "engine/blizzard-core/threads/Lock.h"

void Blizzard::Lock::EventCreate(Event& event) {
    event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
}

void Blizzard::Lock::EventDestroy(Event& event) {
    CloseHandle(event);
}

void Blizzard::Lock::EventSet(Event& event) {
    SetEvent(event);
}

void Blizzard::Lock::EventWaitForever(Event& event) {
    WaitForSingleObject(event, INFINITE);
}

Blizzard::Lock::Event* Blizzard::Lock::EventWait(uint32_t timeout, Event& event) {
    return WaitForSingleObject(event, timeout) == WAIT_OBJECT_0 ? &event : nullptr;
}

Blizzard::Lock::EventObject::EventObject() {
    this->m_event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
}

Blizzard::Lock::EventObject::~EventObject() {
    EventDestroy(this->m_event);
}
