#include <cstdint>
#include <ctime>
#include <windows.h>
#include "engine/platform/Time.h"

int32_t OsGetTimeZone() {
    TIME_ZONE_INFORMATION information;

    if (GetTimeZoneInformation(&information) == TIME_ZONE_ID_INVALID) {
        return 0;
    }

    return -information.Bias;
}

void OsGetTimeStamp(char* buffer, uint32_t size) {
    __time32_t now;
    _time32(&now);
    strftime(buffer, size, "%m%d%y_%H%M%S", _localtime32(&now));
}
