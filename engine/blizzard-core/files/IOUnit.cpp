#include <cstdint>
#include <new>
#include "engine/blizzard-core/files/IOUnit.h"
#include "engine/blizzard-core/files/IOUnitContainer.h"

IOUnit::IOUnit(IOUnit* next, bool ownsMemory) {
    this->m_next = next;
    this->m_ownsMemory = ownsMemory;
    this->m_refCount.m_value = 1;
}

bool IOUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    return this->m_next->Read(buffer, offset, count, bytesRead);
}

bool IOUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    return this->m_next->Write(buffer, offset, count);
}

bool IOUnit::Flush() {
    return this->m_next->Flush();
}

bool IOUnit::GetFileSize(int64_t* size) {
    return this->m_next->GetFileSize(size);
}

bool IOUnit::SetFileSize(int64_t size) {
    return this->m_next->SetFileSize(size);
}

void* IOUnit::Win32Handle() {
    return this->m_next->Win32Handle();
}

IOUnit::~IOUnit() = default;

bool IOUnit::Close() {
    return true;
}

bool IOUnit::Release() {
    bool result = true;
    IOUnit* unit = this;

    do {
        if (unit->m_refCount.Decrement() > 0) {
            break;
        }

        if (!unit->Close()) {
            result = false;
        }

        unit = unit->m_next;
    } while (unit);

    IOUnit* stop = unit;
    unit = this;

    while (unit != stop) {
        IOUnit* next = unit->m_next;
        bool ownsMemory = unit->m_ownsMemory;
        unit->~IOUnit();
        IOUnitContainer::Free(unit, ownsMemory);
        unit = next;
    }

    return result;
}

IORangeUnit::IORangeUnit(int64_t start, int64_t end, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'rang'>(next, ownsMemory) {
    this->m_start = start;
    this->m_end = end;
}

bool IORangeUnit::Clamp(int64_t* offset, uint32_t* count, uint32_t* bytesRead) {
    if (*offset < 0) {
        return false;
    }

    *offset += this->m_start;

    if (*offset + *count > this->m_end) {
        if (*offset >= this->m_end || !bytesRead) {
            return false;
        }

        *count = static_cast<uint32_t>(this->m_end - *offset);
    }

    return true;
}

bool IORangeUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    if (!this->Clamp(&offset, &count, bytesRead)) {
        return false;
    }

    return this->m_next->Read(buffer, offset, count, bytesRead);
}

bool IORangeUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    if (offset < 0) {
        return false;
    }

    int64_t position = this->m_start + offset;

    if (position + count > this->m_end) {
        return false;
    }

    return this->m_next->Write(buffer, position, count);
}

bool IORangeUnit::GetFileSize(int64_t* size) {
    if (!this->m_next->GetFileSize(size)) {
        return false;
    }

    if (*size <= this->m_start) {
        *size = 0;
    } else if (*size < this->m_end) {
        *size -= this->m_start;
    } else {
        *size = this->m_end - this->m_start;
    }

    return true;
}

bool IORangeUnit::SetFileSize(int64_t size) {
    return size == this->m_end - this->m_start;
}

IOLockUnit* IOLockUnit::Create(IOUnitContainer* container, uint32_t flags, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOLockUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOLockUnit(next, ownsMemory);
}

IOLockUnit* IOLockUnit::Create(IOUnitContainer* container, IOUnit* next) {
    return IOLockUnit::Create(container, 0, next);
}

IOLockUnit::IOLockUnit(IOUnit* next, bool ownsMemory) : IOUnitWithIdentifier<'lock'>(next, ownsMemory) {
    this->m_mutex = &this->m_ownMutex;
    Blizzard::Lock::MutexCreate(this->m_ownMutex);
}

IOLockUnit::~IOLockUnit() {
    Blizzard::Lock::MutexDestroy(this->m_ownMutex);
}

bool IOLockUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    Blizzard::Lock::ScopedMutex lock(*this->m_mutex);
    return this->m_next->Read(buffer, offset, count, bytesRead);
}

bool IOLockUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    Blizzard::Lock::ScopedMutex lock(*this->m_mutex);
    return this->m_next->Write(buffer, offset, count);
}

bool IOLockUnit::Flush() {
    Blizzard::Lock::ScopedMutex lock(*this->m_mutex);
    return this->m_next->Flush();
}

bool IOLockUnit::GetFileSize(int64_t* size) {
    Blizzard::Lock::ScopedMutex lock(*this->m_mutex);
    return this->m_next->GetFileSize(size);
}

bool IOLockUnit::SetFileSize(int64_t size) {
    Blizzard::Lock::ScopedMutex lock(*this->m_mutex);
    return this->m_next->SetFileSize(size);
}

void* IOLockUnit::Win32Handle() {
    Blizzard::Lock::ScopedMutex lock(*this->m_mutex);
    return this->m_next->Win32Handle();
}

IORangeUnit* IORangeUnit::Create(IOUnitContainer* container, int64_t start, int64_t end, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (start > end) {
        next->Release();
        return nullptr;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IORangeUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IORangeUnit(start, end, ownsMemory, next);
}
