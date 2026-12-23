#pragma once

#include <cstdint>
#include "engine/platform/TimeManager.h"

float OsGetAsyncTimeSec();
void OsGetTimeStamp(char* buffer, uint32_t size);
int32_t OsGetTimeZone();
void OsTimeStartup(OsTimeManager::TimingMethod method);
void OsTimeShutdown();
