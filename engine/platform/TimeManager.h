#ifndef ENGINE_SOURCE_OS_TIMEMANAGER_H
#define ENGINE_SOURCE_OS_TIMEMANAGER_H

#include <cstdint>

// Keep integer and single-precision conversion factors distinct at native call sites.
constexpr int32_t TIME_MILLISECONDS_PER_SECOND = 1000;
constexpr float TIME_MILLISECONDS_PER_SECOND_FLOAT = 1000.0f;
constexpr float TIME_SECONDS_PER_MILLISECOND_FLOAT = 0.001f;

class OsTimeManager {
    public:
    enum TimingMethod {
        TimingMethodNotSet = -1,
        BestAvailable = 0,
        SystemMethod1 = 1,
        SystemMethod2 = 2,
        // Range bounds named by the 3.0 asserts.
        TimingMethod_First = BestAvailable,
        TimingMethod_FirstActual = SystemMethod1,
        TimingMethod_Last = SystemMethod2,
    };

    // m_timingTestError ("timingTestError" CVar); named from the Calibrate
    // check that sets each value (inferred).
    enum TimingTestError : uint32_t {
        TimingTestError_None = 0,
        TimingTestError_NoPerformanceCounter = 1, // QueryPerformanceFrequency failed
        TimingTestError_ZeroFrequency = 2,
        TimingTestError_TickDrift = 3, // no longer reported: the counter is not timed against GetTickCount
        TimingTestError_NotMonotonic = 4, // no longer reported: the counter is not read on each processor
        TimingTestError_MethodForced = 5, // SystemMethod2 requested after calibration chose SystemMethod1
    };

    double scaleToMs;
    OsTimeManager::TimingMethod activeMethod;
    uint32_t timingTestError; // TimingTestError
    int64_t performanceFrequency;
    double timeBegin;

    OsTimeManager(OsTimeManager::TimingMethod desiredMethod);
    uint64_t Snapshot();

    private:
    OsTimeManager::TimingMethod Calibrate();
    void SetTimingMethod(OsTimeManager::TimingMethod method);
};

uint32_t OsTimeGetTestError();
OsTimeManager::TimingMethod OsTimeGetTimingMethod();
const char* GetTimingMethodName(OsTimeManager::TimingMethod method);
uint32_t OsGetAsyncTimeMs();
uint64_t OsGetAsyncTimeClocks();
int64_t OsGetAsyncClocksPerSecond();
void OsTimeManagerCreate(OsTimeManager::TimingMethod method);
void OsTimeManagerDestroy();
void OsSleep(uint32_t milliseconds);

#endif
