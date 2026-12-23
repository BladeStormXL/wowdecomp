#include "engine/graphics/device/EmergencyMem.h"

EmergencyMem::EmergencyMem() : m_lock(false) {
}

void EmergencyMem::Unlock() {
    this->m_lock = false;
}

void* EmergencyMem::Lock(uint32_t size) {
    if (this->m_data.Count() < size) {
        this->m_data.SetCount(size);
    }

    void* data = this->m_data.Ptr();
    this->m_lock = true;

    return data;
}
