#ifndef WOW_SOURCE_OBJECTALLOC_OBJECTALLOC_H
#define WOW_SOURCE_OBJECTALLOC_OBJECTALLOC_H

#include <cstddef>
#include <cstdint>
#include "engine/base/ObjectAlloc.h"
#include "engine/storm/stpl.h"
#include "engine/memory/IObjectAlloc.h"

class CObjectHeapList {
    private:
    friend uint32_t ObjectAllocAddHeap(uint32_t objectSize, uint32_t objectsPerBlock, const char* name, bool freeEmptyHeaps); // (inferred)
    void FreeEmptyHeaps();

    TSGrowableArray<CObjectHeap> m_heaps;
    uint32_t m_objSize;
    uint32_t m_objsPerBlock;
    uint32_t m_numFullHeaps;
    uint32_t m_hasEmptyHeaps;
    uint32_t m_deleteCount;
    uint32_t m_fullestHeap;
    char m_heapName[80];
    uint64_t m_numAllocs;
    uint32_t m_uint80;
    uint8_t m_freeEmptyHeaps;

    public:
    CObjectHeapList();
    uint32_t BlocksAllocated() const;
    void Delete(uint32_t index);
    int32_t New(uint32_t* index, void** ptr, bool zero);
    uint32_t PercentUsed() const;
    uint32_t TotalHeaps() const;
    void* Ptr(uint32_t index) const; // (inferred)
    const char* GetName() const { return m_heapName; } // (inferred)
    uint32_t GetObjectSize() const { return m_objSize; } // (inferred)
    uint32_t GetObjectsPerBlock() const { return m_objsPerBlock; } // (inferred)
    uint64_t GetNumAllocs() const { return m_numAllocs; } // (inferred)
};

struct OBJALLOCGLOBALS {
    TSGrowableArray<CObjectHeapList> objects;
};

OBJALLOCGLOBALS* GetObjAllocGlobals();
void ObjectAllocDestroy();
void* ObjectPtr(uint32_t heapId, uint32_t memHandle);
void ReleaseObjAllocGlobals();

#endif
