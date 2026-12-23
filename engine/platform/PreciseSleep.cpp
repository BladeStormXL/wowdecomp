#include "Engine/Source/Os/PreciseSleep.h"

#include <windows.h>
#include <mmsystem.h>
#include <emmintrin.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

static constexpr uint64_t NS_PER_SECOND = 1000000000;
static constexpr uint64_t NS_PER_MILLISECOND = 1000000;

// What is left to the spin: more than the timer, or Sleep() at a millisecond, is usually late.
static constexpr uint64_t TIMER_MARGIN_NS = 600000;
static constexpr uint64_t SLEEP_MARGIN_NS = NS_PER_MILLISECOND;

/**
 * @return the timer; null before Windows 10 1803, where Sleep() is made precise to a millisecond instead
 */
static HANDLE CreatePreciseTimer() {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);

    if (!timer) {
        timeBeginPeriod(1);
    }

    return timer;
}

uint64_t OsGetTimeNs() {
    static const uint64_t s_frequency = [] {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        return static_cast<uint64_t>(frequency.QuadPart);
    }();

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);

    const uint64_t count = static_cast<uint64_t>(now.QuadPart);
    return count / s_frequency * NS_PER_SECOND + count % s_frequency * NS_PER_SECOND / s_frequency;
}

void OsSleepUntilNs(uint64_t deadline) {
    static const HANDLE s_timer = CreatePreciseTimer();

    uint64_t now = OsGetTimeNs();

    if (s_timer) {
        if (deadline > now + TIMER_MARGIN_NS) {
            LARGE_INTEGER due;
            due.QuadPart = -static_cast<int64_t>((deadline - now - TIMER_MARGIN_NS) / 100);

            if (SetWaitableTimer(s_timer, &due, 0, nullptr, nullptr, FALSE)) {
                WaitForSingleObject(s_timer, INFINITE);
            }
        }
    } else if (deadline > now + SLEEP_MARGIN_NS) {
        Sleep(static_cast<DWORD>((deadline - now - SLEEP_MARGIN_NS) / NS_PER_MILLISECOND));
    }

    while (OsGetTimeNs() < deadline) {
        _mm_pause();
    }
}
