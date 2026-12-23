#include "tools/render-bench/Clock.h"

#include <windows.h>

// See Clock.h.

static uint32_t s_worldTimeMs;
static thread_local bool s_worldClock;
static bool s_fixedRandom;

uint32_t ClockGet() {
    return s_worldTimeMs;
}

void ClockSet(uint32_t ms) {
    s_worldTimeMs = ms;
}

void ClockAdvance(uint32_t ms) {
    s_worldTimeMs += ms;
}

ClockScope::ClockScope() {
    s_worldClock = true;
}

ClockScope::~ClockScope() {
    s_worldClock = false;
}

void ClockFixRandom() {
    s_fixedRandom = true;
}

double ClockRealSeconds() {
    static const double s_period = [] {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        return 1.0 / static_cast<double>(frequency.QuadPart);
    }();

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * s_period;
}

// The linker's --wrap: every call of OsGetAsyncTimeMs() and rand() from another object comes to these.
extern "C" {
uint32_t __real__Z16OsGetAsyncTimeMsv();
int __real_rand();

uint32_t __wrap__Z16OsGetAsyncTimeMsv() {
    return s_worldClock ? s_worldTimeMs : __real__Z16OsGetAsyncTimeMsv();
}

int __wrap_rand() {
    return s_fixedRandom ? 12345 : __real_rand();
}
}
