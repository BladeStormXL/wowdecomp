#include <cstdarg>
#include <cstdint>
#include "engine/storm/storm.h"

static int32_t ISMemGetAllocator(va_list arglist) {
    *va_arg(arglist, uint32_t*) = SMEM_ALLOCATOR_SYSTEM;
    return 1;
}

static int32_t ISMemGenerateReport(va_list arglist) {
    return 0;
}

static int32_t ISMemMarkAllHeaps(va_list arglist) {
    return 0;
}

static int32_t ISStrI64ToString(va_list arglist) {
    int64_t num = va_arg(arglist, int64_t);
    char* buf = va_arg(arglist, char*);
    uint32_t destsize = va_arg(arglist, uint32_t);
    Int64ToString(num, buf, destsize);
    return 1;
}

int32_t StormCallService(int32_t selector, ...) {
    va_list arglist;
    va_start(arglist, selector);

    int32_t result = 0;

    switch (selector) {
    case STORM_SERVICE_GETALLOCATOR:
        result = ISMemGetAllocator(arglist);
        break;
    case STORM_SERVICE_GENERATEREPORT:
        result = ISMemGenerateReport(arglist);
        break;
    case STORM_SERVICE_I64TOSTRING:
        result = ISStrI64ToString(arglist);
        break;
    case STORM_SERVICE_MARKALLHEAPS:
        result = ISMemMarkAllHeaps(arglist);
        break;
    }

    va_end(arglist);
    return result;
}
