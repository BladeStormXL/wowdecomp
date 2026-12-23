#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/math/cmath.h"

static const SYSMSGSEVERITY s_severities[SYSMSG_NUMTYPES] = { { 0xFF, 0xFF, 0xFF, 0, 10.0f }, { 0xFF, 0xFF, 0x7F, 0, 15.0f }, { 0xFF, 0x7F, 0x7F, 0, 15.0f }, { 0x7F, 0xFF, 0xFF, 0, 20.0f } };

static int32_t s_enabled = 1;

static int32_t s_maxSeverity = SYSMSG_FATAL;

static uint32_t s_categoryFilter = 0xFFFFFFFF;

static int32_t s_minSeverity;

void SysMsgGetSeverityColor(SYSMSG_TYPE severity, float& red, float& g, float& b) {
    red = s_severities[severity].m_red * ONE_OVER_255;
    g = s_severities[severity].m_green * ONE_OVER_255;
    b = s_severities[severity].m_blue * ONE_OVER_255;
}

int32_t SysMsgAdd(const char* text, SYSMSG_TYPE severity) {
    if (!text || severity >= SYSMSG_NUMTYPES) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return 1;
}

int32_t SysMsgAdd(CStatus* status) {
    if (status->IsEmpty()) {
        return 1;
    }

    char* text = status->GetErrorStrAlloc(STATUS_INFO, nullptr);
    int32_t result = SysMsgAdd(text, status->m_highestSeverity);
    SMemFree(text, __FILE__, __LINE__, 0);

    return result;
}

int32_t SysMsgVPrintf(SYSMSG_TYPE severity, uint32_t flags, const char* format, va_list args) {
    char buffer[256];
    _vsnprintf(buffer, sizeof(buffer), format, args);
    buffer[255] = '\0';

    if (severity < SYSMSG_NUMTYPES) {
        return 1;
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);

    return 0;
}

int32_t SysMsgPrintf(SYSMSG_TYPE severity, uint32_t flags, const char* format, ...) {
    va_list args;
    va_start(args, format);

    if (format) {
        char buffer[256];
        _vsnprintf(buffer, sizeof(buffer), format, args);
        buffer[255] = '\0';

        if (severity < SYSMSG_NUMTYPES) {
            return 1;
        }
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);

    return 0;
}

int32_t SysMsgPrintf(SYSMSG_TYPE severity, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int32_t result = SysMsgVPrintf(severity, SYSMSG_FILTER_GENERAL, format, args);
    va_end(args);

    return result;
}

void SysMsgEnable(BOOL enable) {
    s_enabled = enable;
}

void SysMsgSetMinDisplayLevel(int32_t minSeverity) {
    STORM_ASSERT(minSeverity < SYSMSG_NUMTYPES);

    s_minSeverity = minSeverity;

    if (s_maxSeverity < minSeverity) {
        s_maxSeverity = minSeverity;
    }
}

void SysMsgSetMaxDisplayLevel(int32_t maxSeverity) {
    STORM_ASSERT(maxSeverity < SYSMSG_NUMTYPES);

    s_maxSeverity = maxSeverity;

    if (s_minSeverity > maxSeverity) {
        s_minSeverity = maxSeverity;
    }
}

int32_t SysMsgGetMinDisplayLevel() {
    return s_minSeverity;
}

int32_t SysMsgGetMaxDisplayLevel() {
    return s_maxSeverity;
}

void SysMsgSetFilter(uint32_t filter) {
    s_categoryFilter = filter;
}

uint32_t SysMsgGetFilter() {
    return s_categoryFilter;
}

void SysMsgInitialize() {
    s_enabled = 1;
    s_minSeverity = SYSMSG_INFO;
    s_maxSeverity = SYSMSG_FATAL;
    s_categoryFilter = 0xFFFFFFFF;
}

void SysMsgSetCallback(void (*callback)(const char* text, SYSMSG_TYPE severity)) {
}

void SysMsgShutdown() {
    s_enabled = 0;
}
