#ifndef ENGINE_SOURCE_BASE_HANDLE_H
#define ENGINE_SOURCE_BASE_HANDLE_H

#include <cstdint>
#include "engine/base/Types.h"
#include "engine/storm/storm.h"

class CHandleObject {
    public:
    /* 0004 */ int32_t m_refcount;

    virtual ~CHandleObject();
    virtual const char* GetObjectName();

    CHandleObject();

    // INLINED (name inferred): 12213 Base.h.
    void Release() {
        STORM_ASSERT(this->m_refcount > 0);

        if (this->m_refcount-- == 1) {
            delete this;
        }
    }
};

void HandleClose(HOBJECT handle);
int32_t HandleCompare(HOBJECT a, HOBJECT b);
HOBJECT HandleCreate(CHandleObject* ptr, const char* handleName);
CHandleObject* HandleDereference(HOBJECT handle);
void HandleDestroy();
HOBJECT HandleDuplicate(HOBJECT handle);
void HandleInitialize();

#endif
