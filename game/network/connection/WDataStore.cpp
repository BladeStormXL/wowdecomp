#include "game/network/connection/WDataStore.h"
#include <cstring>
#include "engine/base/ObjectAlloc.h"
#include "engine/storm/storm.h"

// Buffer heap sizes; names from the 12213 InternalFetchWrite assertion.
static const uint32_t SMALL_BUFFER_SIZE = 0x300;
static const uint32_t LARGE_BUFFER_SIZE = 0x4000;
static const uint32_t SUPER_BUFFER_SIZE = 0x40040;

static WDataStoreHeap* s_smallBufferHeap;

static WDataStoreHeap* s_largeBufferHeap;

static WDataStoreHeap* s_superBufferHeap;

static bool s_initialized;

WDataStore::WDataStore() {
    this->InternalInitialize(this->m_data, this->m_base, this->m_alloc);
}

WDataStore::~WDataStore() {
    if (this->m_alloc != -1) {
        this->InternalDestroy(this->m_data, this->m_base, this->m_alloc);
    }
}

void WDataStore::InternalInitialize(uint8_t*& data, uint32_t& base, uint32_t& alloc) {
    this->m_bufferObj = nullptr;
    alloc = 0;
    data = nullptr;
    base = 0;
    this->m_chunkSize = 256;
}

uint8_t* WDataStore::GetHeaderSpace(uint32_t bytes) {
    if (!this->m_bufferObj || bytes > sizeof(this->m_bufferObj->unk_0004)) {
        return nullptr;
    }

    return reinterpret_cast<uint8_t*>(this->m_bufferObj + 1) - bytes;
}

void WDataStoreHeap::Delete(WDATASTOREBUFFER* buffer) {
    ObjectFree(this->m_heapId, buffer->m_memHandle);
}

void WDataStore::StaticDestroy() {
    delete s_smallBufferHeap;
    delete s_largeBufferHeap;
    delete s_superBufferHeap;
    s_initialized = false;
}

void WDataStore::StaticInitialize() {
    if (s_initialized) {
        return;
    }

    s_smallBufferHeap = new (__FILE__, __LINE__) WDataStoreHeap{ObjectAllocAddHeap(800, 256, "WDataStoreSmallBuffer", true)};
    s_largeBufferHeap = new (__FILE__, __LINE__) WDataStoreHeap{ObjectAllocAddHeap(0x4020, 16, "WDataStoreLargeBuffer", true)};
    s_superBufferHeap = new (__FILE__, __LINE__) WDataStoreHeap{ObjectAllocAddHeap(0x40060, 4, "WDataStoreSuperBuffer", true)};
    s_initialized = true;
}

void WDataStore::InternalDestroy(uint8_t*& data, uint32_t& base, uint32_t& alloc) {
    if (this->m_bufferObj) {
        if (alloc == SMALL_BUFFER_SIZE) {
            ObjectFree(s_smallBufferHeap->m_heapId, this->m_bufferObj->m_memHandle);
            this->m_bufferObj = nullptr;
        } else if (alloc == LARGE_BUFFER_SIZE) {
            ObjectFree(s_largeBufferHeap->m_heapId, this->m_bufferObj->m_memHandle);
            this->m_bufferObj = nullptr;
        } else if (alloc == SUPER_BUFFER_SIZE) {
            ObjectFree(s_superBufferHeap->m_heapId, this->m_bufferObj->m_memHandle);
            this->m_bufferObj = nullptr;
        }
    } else if (data) {
        SMemFree(data, __FILE__, __LINE__, 0);
    }

    data = nullptr;
    base = 0;
    alloc = 0;
}

void WDataStore::FreeBuffer(void* buffer, uint32_t size) {
    WDATASTOREBUFFER* header = static_cast<WDATASTOREBUFFER*>(buffer) - 1;

    if (size <= SMALL_BUFFER_SIZE) {
        ObjectFree(s_smallBufferHeap->m_heapId, header->m_memHandle);
    } else if (size <= LARGE_BUFFER_SIZE) {
        ObjectFree(s_largeBufferHeap->m_heapId, header->m_memHandle);
    } else if (size <= SUPER_BUFFER_SIZE) {
        ObjectFree(s_superBufferHeap->m_heapId, header->m_memHandle);
    } else {
        SMemFree(buffer, __FILE__, __LINE__, 0);
    }
}

WDATASTOREBUFFER* WDataStoreHeap::New() {
    uint32_t memHandle;
    WDATASTOREBUFFER* buffer = nullptr;

    if (ObjectAlloc(this->m_heapId, &memHandle, reinterpret_cast<void**>(&buffer), false)) {
        buffer->m_memHandle = memHandle;
        return buffer;
    }

    return nullptr;
}

int32_t WDataStore::InternalFetchWrite(uint32_t pos, uint32_t bytes, uint8_t*& data, uint32_t& base, uint32_t& alloc, const char* fileName, int32_t lineNumber) {
    if (!s_initialized) {
        WDataStore::StaticInitialize();
    }

    STORM_ASSERT(alloc == 0 || alloc == SMALL_BUFFER_SIZE || alloc == LARGE_BUFFER_SIZE || alloc >= SUPER_BUFFER_SIZE);
    uint32_t size = pos + bytes;
    uint32_t oldAlloc = alloc;

    if (size < oldAlloc) {
        return 1;
    }

    WDATASTOREBUFFER* oldBuffer = this->m_bufferObj;

    if (size <= SMALL_BUFFER_SIZE) {
        WDATASTOREBUFFER* buffer = s_smallBufferHeap->New();

        if (data) {
            memcpy(buffer + 1, data, alloc);
        }

        data = reinterpret_cast<uint8_t*>(buffer + 1);
        alloc = SMALL_BUFFER_SIZE;
        this->m_bufferObj = buffer;
    } else if (size <= LARGE_BUFFER_SIZE) {
        WDATASTOREBUFFER* buffer = s_largeBufferHeap->New();

        if (data) {
            memcpy(buffer + 1, data, alloc);
        }

        data = reinterpret_cast<uint8_t*>(buffer + 1);
        alloc = LARGE_BUFFER_SIZE;
        this->m_bufferObj = buffer;
    } else if (size <= SUPER_BUFFER_SIZE) {
        WDATASTOREBUFFER* buffer = s_superBufferHeap->New();

        if (data) {
            memcpy(buffer + 1, data, alloc);
        }

        data = reinterpret_cast<uint8_t*>(buffer + 1);
        alloc = SUPER_BUFFER_SIZE;
        this->m_bufferObj = buffer;
    } else {
        uint32_t newAlloc = ~(this->m_chunkSize - 1) & (this->m_chunkSize + size - 1);

        if (oldBuffer) {
            uint8_t* newData = static_cast<uint8_t*>(CDataStore::Alloc(newAlloc, fileName ? fileName : __FILE__, lineNumber ? lineNumber : __LINE__));
            memcpy(newData, data, alloc);
            data = newData;
            this->m_bufferObj = nullptr;
        } else {
            data = static_cast<uint8_t*>(CDataStore::ReAlloc(data, newAlloc, fileName ? fileName : __FILE__, lineNumber ? lineNumber : __LINE__));
        }

        alloc = newAlloc;
    }

    if (oldBuffer) {
        switch (oldAlloc) {
            case SMALL_BUFFER_SIZE:
                ObjectFree(s_smallBufferHeap->m_heapId, oldBuffer->m_memHandle);
                return 1;

            case LARGE_BUFFER_SIZE:
                ObjectFree(s_largeBufferHeap->m_heapId, oldBuffer->m_memHandle);
                return 1;

            case SUPER_BUFFER_SIZE:
                s_superBufferHeap->Delete(oldBuffer);
                break;
        }
    }

    return 1;
}

void* WDataStore::AllocBuffer(uint32_t size) {
    if (size <= SMALL_BUFFER_SIZE) {
        return s_smallBufferHeap->New() + 1;
    }

    if (size <= LARGE_BUFFER_SIZE) {
        return s_largeBufferHeap->New() + 1;
    }

    if (size <= SUPER_BUFFER_SIZE) {
        return s_superBufferHeap->New() + 1;
    }

    return SMemAlloc(size, __FILE__, __LINE__, 0);
}
