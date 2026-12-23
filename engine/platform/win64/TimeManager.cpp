#if defined(WOWDECOMP_ARCH_64)

#include <cstdint>
#include <windows.h>
#include <cstdlib>
#include <new>
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"

// STATIC: 0x00D4159C
static OsTimeManager* s_OsTimeMgr;

OsTimeManager::TimingMethod OsTimeManager::Calibrate() {
    // The counter of the system is steady and the same on every processor on all the systems the client runs on, so
    // it is taken as soon as it exists; nothing is timed and no thread is moved to find out.
    LARGE_INTEGER frequency = {};

    if (!QueryPerformanceFrequency(&frequency)) {
        this->performanceFrequency = 0;
        this->timingTestError = TimingTestError_NoPerformanceCounter;
        return SystemMethod1;
    }

    this->performanceFrequency = frequency.QuadPart;

    if (!this->performanceFrequency) {
        this->timingTestError = TimingTestError_ZeroFrequency;
        return SystemMethod1;
    }

    this->timingTestError = TimingTestError_None;

    return SystemMethod2;
}

// OFFSET: 0x0086AD50
uint32_t OsTimeGetTestError() {
    return s_OsTimeMgr->timingTestError;
}

// OFFSET: 0x0086AD60
OsTimeManager::TimingMethod OsTimeGetTimingMethod() {
    return s_OsTimeMgr->activeMethod;
}

// OFFSET: 0x0086AD70
const char* GetTimingMethodName(OsTimeManager::TimingMethod method) {
    switch (method) {
        case OsTimeManager::TimingMethodNotSet:
            return "[Not Set]";

        case OsTimeManager::BestAvailable:
            return "[Best Available]";

        case OsTimeManager::SystemMethod1:
            return "GetTickCount";

        case OsTimeManager::SystemMethod2:
            return "QueryPerformanceCounter";

        default:
            return "[Unknown]";
    }
}

// OFFSET: 0x0086ADC0
uint64_t OsTimeManager::Snapshot() {
    switch (this->activeMethod) {
        case SystemMethod1:
            break;

        case SystemMethod2: {
            LARGE_INTEGER count;
            QueryPerformanceCounter(&count);
            return static_cast<int64_t>(static_cast<double>(count.QuadPart) * this->scaleToMs + this->timeBegin);
        }

        default:
            break;
    }

    int64_t ticks = GetTickCount();
    return static_cast<int64_t>(static_cast<double>(ticks) * this->scaleToMs + this->timeBegin);
}

// OFFSET: 0x0086AE20
uint32_t OsGetAsyncTimeMs() {
    return static_cast<uint32_t>(s_OsTimeMgr->Snapshot());
}

// OFFSET: 0x0086AE30
uint64_t OsGetAsyncTimeClocks() {
    switch (s_OsTimeMgr->activeMethod) {
        case OsTimeManager::SystemMethod1:
            break;

        case OsTimeManager::SystemMethod2: {
            LARGE_INTEGER count;
            QueryPerformanceCounter(&count);
            return count.QuadPart;
        }

        default:
            break;
    }

    return GetTickCount();
}

// OFFSET: 0x0086AE70
int64_t OsGetAsyncClocksPerSecond() {
    switch (s_OsTimeMgr->activeMethod) {
        case OsTimeManager::SystemMethod1:
            break;

        case OsTimeManager::SystemMethod2:
            return s_OsTimeMgr->performanceFrequency;

        default:
            break;
    }

    return 1000;
}

// INLINED (name inferred): a separate function in 3.0 (W32/TimeManager.cpp:112), folded into the constructor by 3.3.5.
void OsTimeManager::SetTimingMethod(OsTimeManager::TimingMethod method) {
    STORM_ASSERT(this->activeMethod == TimingMethodNotSet); // 3.0: "activeMethod == TimingMethodNotSet"
    STORM_ASSERT(method >= TimingMethod_FirstActual && method <= TimingMethod_Last); // 3.0: "method >= TimingMethod_FirstActual && method <= TimingMethod_Last"

    this->activeMethod = method;

    int64_t clocksPerSecond;
    switch (method) {
        case SystemMethod1:
            clocksPerSecond = 1000;
            break;

        case SystemMethod2:
            clocksPerSecond = this->performanceFrequency;
            break;

        default:
            clocksPerSecond = 1000;
            break;
    }

    this->scaleToMs = 1000.0 / static_cast<double>(clocksPerSecond);
    this->timeBegin = 0.0;
}

// OFFSET: 0x0086AEA0
OsTimeManager::OsTimeManager(OsTimeManager::TimingMethod desiredMethod) {
    STORM_ASSERT(desiredMethod >= TimingMethod_First && desiredMethod <= TimingMethod_Last); // 3.0: "desiredMethod >= TimingMethod_First && desiredMethod <= TimingMethod_Last"

    this->activeMethod = TimingMethodNotSet;

    OsTimeManager::TimingMethod calibrated = this->Calibrate();
    if (desiredMethod != BestAvailable && calibrated != desiredMethod) {
        if (desiredMethod == SystemMethod2 && calibrated == SystemMethod1) {
            this->timingTestError = TimingTestError_MethodForced;
        }

        calibrated = desiredMethod;
    }

    this->SetTimingMethod(calibrated);
}

// OFFSET: 0x0086AF20
void OsTimeManagerCreate(OsTimeManager::TimingMethod method) {
    STORM_ASSERT(!s_OsTimeMgr); // 3.0: "!s_OsTimeMgr"
    s_OsTimeMgr = new (SMemAlloc(sizeof(OsTimeManager), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY)) OsTimeManager(method);
}

// OFFSET: 0x0086AF60
void OsTimeManagerDestroy() {
    if (s_OsTimeMgr) {
        delete s_OsTimeMgr;
        s_OsTimeMgr = nullptr;
    }
}

// OFFSET: 0x0086B280
void OsSleep(uint32_t milliseconds) {
    Sleep(milliseconds);
}

#endif
