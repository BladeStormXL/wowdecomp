#ifndef ENGINE_SOURCE_BASE_STATUS_H
#define ENGINE_SOURCE_BASE_STATUS_H

#include <cstddef>
#include <cstdint>
#include "engine/base/Types.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"

class CStatus {
    public:
    struct STATUSENTRY {
        char* text;
        STATUS_TYPE severity;
        TSLink<CStatus::STATUSENTRY> link;

        ~STATUSENTRY();
    };

    TSExplicitList<CStatus::STATUSENTRY, offsetof(CStatus::STATUSENTRY, link)> m_statusList;
    STATUS_TYPE m_highestSeverity;

    virtual ~CStatus();
    virtual void Display();
    virtual void Add(STATUS_TYPE severity, const char* format, ...);
    virtual void Add(const CStatus& source);
    virtual void Prepend(STATUS_TYPE severity, const char* format, ...);

    CStatus();
    void Clear();
    char* GetErrorStr(char* buffer, size_t bufchars, STATUS_TYPE minSeverity, const char* separator);
    char* GetErrorStrAlloc(STATUS_TYPE minSeverity, const char* separator);
    uint32_t GetErrorStrLen(STATUS_TYPE minSeverity, const char* separator);
    int32_t IsEmpty();
};

CStatus& GetGlobalStatusObj();

#endif
