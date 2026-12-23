#include <cstdint>
#include <cstring>
#include <new>
#include "engine/base/RCString.h"
#include "engine/storm/storm.h"

CStringManager* CStringManager::s_stringManager;

RCString::RCString() {
    this->Copy(nullptr);
}

RCString::~RCString() = default;

void RCString::Copy(const RCString& source) {
    this->m_str = source.m_str;
}

CStringMemory::CStringMemory() {
    this->AllocateBlock(0);
}

CStringMemory::~CStringMemory() {
    for (uint32_t i = 0; i < this->Count(); i++) {
        SMemFree(this->m_data[i], __FILE__, __LINE__, 0);
    }
}

void CStringMemory::AllocateBlock(uint32_t size) {
    if (size < 0x10000) {
        size = 0x10000;
    }

    uint32_t index = this->Count();
    this->SetCount(index + 1);
    (*this)[index] = SMemAlloc(size, __FILE__, __LINE__, 0);
    this->m_cursor = static_cast<char*>((*this)[index]);
    this->m_blockEnd = this->m_cursor + size;
}

char* CStringMemory::New(const char* str) {
    uint32_t bytes = (SStrLen(str) + sizeof(char*) + 4) & ~3;

    if (this->m_cursor + bytes > this->m_blockEnd) {
        this->AllocateBlock(bytes);
    }

    char* entry = this->m_cursor;
    SStrCopy(entry + sizeof(char*), str, STORM_MAX_STR);
    this->m_cursor += bytes;

    return entry;
}

const char* CStringManager::Add(const char* str) {
    STORM_ASSERT(str != NULL);

    uint32_t index = SStrHashHT(str) % 521;

    for (char* entry = this->m_buckets[index]; entry; entry = *reinterpret_cast<char**>(entry)) {
        if (!SStrCmp(str, entry + sizeof(char*), STORM_MAX_STR)) {
            return entry + sizeof(char*);
        }
    }

    char* entry = this->m_memory.New(str);
    *reinterpret_cast<char**>(entry) = this->m_buckets[index];
    this->m_buckets[index] = entry;

    return entry + sizeof(char*);
}

CStringManager::CStringManager() {
    memset(this->m_buckets, 0, sizeof(this->m_buckets));
}

void CStringManager::DestroyManager() {
    delete CStringManager::s_stringManager;
    CStringManager::s_stringManager = nullptr;
}

CStringManager* CStringManager::Get() {
    if (!CStringManager::s_stringManager) {
        void* mem = SMemAlloc(sizeof(CStringManager), __FILE__, __LINE__, 0);
        CStringManager::s_stringManager = mem ? new (mem) CStringManager() : nullptr;
    }

    return CStringManager::s_stringManager;
}

void RCString::Copy(const char* source) {
    if (!source) {
        this->m_str = nullptr;
        return;
    }

    CStringManager* pManager = CStringManager::Get();

    if (!pManager) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    this->m_str = pManager->Add(source);
}
