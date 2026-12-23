#include <cstdarg>
#include <cstdint>
#include <cstring>
#include "engine/base/Status.h"
#include "engine/storm/storm.h"

static CStatus s_errorList;

CStatus::STATUSENTRY::~STATUSENTRY() {
    if (this->text) {
        SMemFree(this->text, __FILE__, __LINE__, 0);
    }
}

CStatus::CStatus() {
    this->m_highestSeverity = STATUS_INFO;
}

void CStatus::Clear() {
    this->m_statusList.Clear();
    this->m_highestSeverity = STATUS_INFO;
}

CStatus& GetGlobalStatusObj() {
    return s_errorList;
}

void CStatus::Add(const CStatus& source) {
    CStatus& src = const_cast<CStatus&>(source);

    for (STATUSENTRY* entry = src.m_statusList.Head(); entry; entry = src.m_statusList.Next(entry)) {
        this->Add(entry->severity, entry->text);
    }
}

int32_t CStatus::IsEmpty() {
    return this->m_statusList.Head() == nullptr;
}

char* CStatus::GetErrorStr(char* buffer, size_t bufchars, STATUS_TYPE minSeverity, const char* separator) {
    STORM_ASSERT(buffer);

    char* curr = buffer;
    *curr = 0;

    size_t separatorchars = separator && *separator ? SStrLen(separator) : 0;

    for (STATUSENTRY* entry = this->m_statusList.Head(); entry; entry = this->m_statusList.Next(entry)) {
        if (entry->severity < minSeverity) {
            continue;
        }

        size_t textchars = SStrLen(entry->text);

        if (textchars + separatorchars >= bufchars) {
            return buffer;
        }

        SStrCopy(curr, entry->text, bufchars);
        curr += textchars;
        bufchars -= textchars;

        if (separatorchars) {
            SStrPack(curr, separator, bufchars);
            bufchars -= separatorchars;
            curr += separatorchars;
        }
    }

    return buffer;
}

uint32_t CStatus::GetErrorStrLen(STATUS_TYPE minSeverity, const char* separator) {
    size_t separatorchars = 0;
    uint32_t length = 0;

    if (separator && *separator) {
        separatorchars = SStrLen(separator);
    }

    for (STATUSENTRY* entry = this->m_statusList.Head(); entry; entry = this->m_statusList.Next(entry)) {
        if (entry->severity >= minSeverity) {
            length += SStrLen(entry->text) + separatorchars;
        }
    }

    return length;
}

char* CStatus::GetErrorStrAlloc(STATUS_TYPE minSeverity, const char* separator) {
    size_t bufchars = this->GetErrorStrLen(minSeverity, separator) + 1;
    char* buffer = static_cast<char*>(SMemAlloc(bufchars, __FILE__, __LINE__, 0));

    if (buffer) {
        this->GetErrorStr(buffer, bufchars, minSeverity, separator);
    }

    return buffer;
}

void CStatus::Prepend(STATUS_TYPE severity, const char* format, ...) {
    char buffer[256];
    memset(buffer, 0, sizeof(buffer));

    if (!format) {
        DebugValidate("format");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    va_list args;
    va_start(args, format);
    SStrVPrintf(buffer, sizeof(buffer), format, args);

    if (!buffer[0]) {
        return;
    }

    STATUSENTRY* entry = this->m_statusList.NewNode(TSLIST_LINK_AFTER, 0, 0);
    entry->text = SStrDupA(buffer, __FILE__, __LINE__);
    entry->severity = severity;

    if (severity > this->m_highestSeverity) {
        this->m_highestSeverity = severity;
    }
}

void CStatus::Add(STATUS_TYPE severity, const char* format, ...) {
    char buffer[256];
    memset(buffer, 0, sizeof(buffer));

    if (!format) {
        DebugValidate("format");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    va_list args;
    va_start(args, format);
    SStrVPrintf(buffer, sizeof(buffer), format, args);

    if (!buffer[0]) {
        return;
    }

    STATUSENTRY* entry = this->m_statusList.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    entry->text = SStrDupA(buffer, __FILE__, __LINE__);
    entry->severity = severity;

    if (severity > this->m_highestSeverity) {
        this->m_highestSeverity = severity;
    }
}

CStatus::~CStatus() {
    this->Clear();
}

void CStatus::Display() {
}
