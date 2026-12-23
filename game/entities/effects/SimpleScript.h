#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_SIMPLESCRIPT_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_SIMPLESCRIPT_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

struct SimpleScriptFunction {
    int32_t id;
    int32_t luaRef;
    int32_t inputNumberCount;
    int32_t inputStringCount;
    int32_t outputNumberCount;
    int32_t outputStringCount;
};

struct SimpleScriptFunctionDesc {
    const char* m_name;
    const char** m_args;
    const char** m_stringArgs;
    const char* m_body;
    const char** m_returns;
    const char** m_stringReturns;
};

struct SimpleScriptIO {
    int32_t numberMaxCount;
    int32_t numberCount;
    double* numbers; // (inferred)
    int32_t stringMaxCount;
    uint32_t stringSize;
    int32_t stringCount;
    char* strings;
};

class CSimpleScriptManager {
    private:
    static void (*s_callbacks[16])(uint32_t);
    static uint32_t s_callbackCount;
    static CSimpleScriptManager* s_instance;

    int32_t m_hashMask;
    TSGrowableArray<SimpleScriptFunction>* m_buckets;
    int32_t m_envRef;

    CSimpleScriptManager();
    void CopyGlobal(const char* name);
    int32_t Execute(const char* script, const char* name);
    SimpleScriptFunction* GetFunction(uint32_t handle);
    int32_t Init(uint32_t hashMaskBitCount);
    void Uninit();

    public:
    static CSimpleScriptManager* GetInstance() { return s_instance; } // (inferred)
    static void Create();
    static void Destroy();
    static int32_t RegisterCallback(void (*callback)(uint32_t));
    static void UnregisterCallback(void (*callback)(uint32_t));

    int32_t IsInited() const {
        return this->m_hashMask != -1;
    }

    int32_t CallFunction(uint32_t handle, const SimpleScriptIO& input, SimpleScriptIO& output);
    uint32_t FindFunction(int32_t id) const;
    uint32_t CreateFunction(int32_t id, const SimpleScriptFunctionDesc& desc);
};

#endif
