#include <cstdint>
#include "engine/platform/Time.h"
#include "engine/platform/TimeManager.h"

float OsGetAsyncTimeSec() {
    return static_cast<float>(OsGetAsyncTimeMs()) * 0.001f;
}

void OsTimeStartup(OsTimeManager::TimingMethod method) {
    OsTimeManagerCreate(method);
}

void OsTimeShutdown() {
    OsTimeManagerDestroy();
}
