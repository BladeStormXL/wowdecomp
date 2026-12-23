#ifndef ENGINE_SOURCE_BASE_CDATAALLOCATOR_H
#define ENGINE_SOURCE_BASE_CDATAALLOCATOR_H

#include <cstdint>
#include <new>
#include <typeinfo>
#include "engine/storm/storm.h"

class CDataAllocator {
    public:
    struct Block {
        Block* m_next;
    };

    struct Data {
        Data* m_next;
    };

    uint32_t m_bytesPerData;
    uint32_t m_dataPerBlock;
    uint32_t m_dataUsed;
    Block* m_blockList;
    Data* m_dataList;

    CDataAllocator(uint32_t bytesPerData, uint32_t dataPerBlock);
    ~CDataAllocator();
    void Clear(const char* fileName, int32_t lineNumber, int32_t reportLeaks);
    uint32_t BytesPerData() const {
        return this->m_bytesPerData;
    }

    void* GetData(int32_t zero, const char* fileName, int32_t lineNumber);
    void PutData(void* data, const char* fileName, int32_t lineNumber);

    template <class T>
    T* New(int32_t zero);

    template <class T>
    void Delete(T* object);
};

template <class T>
T* CDataAllocator::New(int32_t zero) {
    void* data = this->GetData(zero, typeid(T).name(), SLOG_OBJECT);
    return data ? new (data) T : nullptr;
}

template <class T>
void CDataAllocator::Delete(T* object) {
    object->~T();
    this->PutData(object, nullptr, 0);
}

#endif
