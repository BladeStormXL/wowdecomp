#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_TIME_TYPES_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_TIME_TYPES_H

#include <cstddef>
#include <cstdint>

namespace Blizzard {
namespace Time {

typedef int64_t Timestamp;

struct TimeRec {
    int32_t year;
    int32_t month;
    int32_t day;
    int32_t hour;
    int32_t minute;
    int32_t second;
    int32_t nanosecond;
    int32_t weekday;
    int32_t yearday;
};

}
}

#endif
