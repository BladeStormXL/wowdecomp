#include <cstdint>
#include "engine/base/Prop.h"
#include "engine/platform/Tls.h"
#include "engine/storm/storm.h"

static uint32_t s_tlsIndex;

void PropInitialize() {
    s_tlsIndex = OsTlsAlloc();
    OsTlsSetValue(s_tlsIndex, nullptr);
}

void PropDestroy() {
    OsTlsFree(s_tlsIndex);
}

void PropSelectContext(HPROPCONTEXT context) {
    OsTlsSetValue(s_tlsIndex, context);
}

HPROPCONTEXT PropGetSelectedContext() {
    STORM_ASSERT(s_tlsIndex != 0xFFFFFFFF);

    return static_cast<HPROPCONTEXT>(OsTlsGetValue(s_tlsIndex));
}

void* PropGet(PROPERTY id) {
    void** context = static_cast<void**>(OsTlsGetValue(s_tlsIndex));
    return context ? context[id] : nullptr;
}

void PropSet(PROPERTY id, void* value) {
    void** context = static_cast<void**>(OsTlsGetValue(s_tlsIndex));

    if (context) {
        context[id] = value;
    }
}

HPROPCONTEXT PropCreateContext() {
    return static_cast<HPROPCONTEXT>(SMemAlloc(PROPERTIES * sizeof(void*), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY));
}

void PropDeleteContext(HPROPCONTEXT context) {
    delete context;
}
