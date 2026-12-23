#include <cstdint>
#include "engine/base/Handle.h"
#include "engine/storm/storm.h"

CHandleObject::CHandleObject() {
    this->m_refcount = 0;
}

CHandleObject::~CHandleObject() = default;

const char* CHandleObject::GetObjectName() {
    return nullptr;
}

int32_t HandleCompare(HOBJECT a, HOBJECT b) {
    return static_cast<int32_t>(a - b);
}

void HandleClose(HOBJECT handle) {
    HandleDereference(handle)->Release();
}

HOBJECT HandleCreate(CHandleObject* ptr, const char* handleName) {
    if (!ptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    ptr->m_refcount++;
    return reinterpret_cast<HOBJECT>(ptr);
}

CHandleObject* HandleDereference(HOBJECT handle) {
    return reinterpret_cast<CHandleObject*>(handle);
}

HOBJECT HandleDuplicate(HOBJECT handle) {
    if (handle) {
        HandleDereference(handle)->m_refcount++;
    }

    return handle;
}

void HandleDestroy() {
}

void HandleInitialize() {
}
