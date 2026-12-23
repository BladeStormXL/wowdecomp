#pragma once

#include <cstddef>
#include <cstdint>

namespace Blizzard {
namespace Time {

using Timestamp = int64_t;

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
