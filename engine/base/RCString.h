#ifndef ENGINE_SOURCE_BASE_RCSTRING_H
#define ENGINE_SOURCE_BASE_RCSTRING_H

#include <cstdint>
#include "engine/base/RefCount.h"
#include "engine/storm/stpl.h"

class RCString : public TRefCnt {
    public:
    const char* m_str;

    RCString();
    virtual ~RCString();
    void Copy(const RCString& source);
    void Copy(const char* source);
};

class CStringMemory : public TSGrowableArray<void*> {
    public:
    char* m_cursor;
    char* m_blockEnd;

    CStringMemory();
    ~CStringMemory();
    void AllocateBlock(uint32_t size);
    char* New(const char* str);
};

class CStringManager {
    friend class RCString; // (inferred) uses Get
    public:
    char* m_buckets[521];
    CStringMemory m_memory;

    static void DestroyManager();

    CStringManager();
    const char* Add(const char* str);

    protected:
    static CStringManager* s_stringManager;
    static CStringManager* Get();
};

#endif
