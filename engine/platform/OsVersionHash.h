#ifndef ENGINE_SOURCE_OS_OSVERSIONHASH_H
#define ENGINE_SOURCE_OS_OSVERSIONHASH_H

#include <cstdint>
#include "engine/storm/stpl.h"

class OsFileVersionInfo {
    public:
    TSFixedArray<uint8_t> m_data;
    uint16_t m_fileVersion[4];
    uint16_t m_productVersion[4];

    OsFileVersionInfo(const char* filename);
};

class IOsVersionHashCallback {
    public:
    virtual void Process(const void* data, uint32_t size) = 0;
};

template <class T>
class IOsVersionHashCallback2 : public IOsVersionHashCallback {
    public:
    T* m_object;

    IOsVersionHashCallback2(T* object);
    void Process(const void* data, uint32_t size) override;
};

struct OsVersionHashEntry {
    enum TYPE : uint32_t {
        IMPORT_THUNKS = 0,
        IMPORT_DESCRIPTOR = 1,
        RELOCATION = 2,
        ZEROES = 3
    };

    uint32_t m_offset;
    uint32_t m_size;
    TYPE m_type;
    uint32_t m_param;
};

class OsVersionHash {
    public:
    OsVersionHashEntry* m_entries;
    uint32_t m_count;
    uint32_t m_capacity;

    OsVersionHash();
    ~OsVersionHash();
    bool AddEntry(const OsVersionHashEntry& entry);
    const OsVersionHashEntry& Entry(uint32_t index) const;
};

int32_t IOsVersionChecksum(IOsVersionHashCallback& callback, const char* name, int32_t isExecutable);

template <class T>
IOsVersionHashCallback2<T>::IOsVersionHashCallback2(T* object) : m_object(object) {
}

template <class T>
void IOsVersionHashCallback2<T>::Process(const void* data, uint32_t size) {
    this->m_object->Process(data, size);
}

#endif
