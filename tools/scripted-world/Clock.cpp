#include "tools/scripted-world/ScriptedWorld.h"

#include <atomic>
#include <windows.h>

// The clock of the client. Every thread reads the same one, and it moves by the frames only: what the client does at a
// given time of a scene is the same from one run to the next, whatever the speed of the computer.

static std::atomic<uint32_t> s_now{ 1000 };
static uint32_t s_frames;
static bool s_real;
static bool s_paced = true;
static LARGE_INTEGER s_frequency;
static LARGE_INTEGER s_lastFrame;

extern "C" uint32_t __real__Z16OsGetAsyncTimeMsv();

// The linker's --wrap: every call of OsGetAsyncTimeMs() from another object comes here.
extern "C" uint32_t __wrap__Z16OsGetAsyncTimeMsv() {
    return s_real ? __real__Z16OsGetAsyncTimeMsv() : s_now.load();
}

uint32_t ClockNow() {
    return __wrap__Z16OsGetAsyncTimeMsv();
}

uint32_t ClockSinceStartMs() {
    FILETIME created;
    FILETIME other[3];
    FILETIME now;

    if (!GetProcessTimes(GetCurrentProcess(), &created, &other[0], &other[1], &other[2])) {
        return 0;
    }

    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER from;
    ULARGE_INTEGER to;
    from.LowPart = created.dwLowDateTime;
    from.HighPart = created.dwHighDateTime;
    to.LowPart = now.dwLowDateTime;
    to.HighPart = now.dwHighDateTime;
    return to.QuadPart > from.QuadPart ? static_cast<uint32_t>((to.QuadPart - from.QuadPart) / 10000) : 0;
}

void ClockConfigure(bool real, bool paced) {
    s_real = real;
    s_paced = paced;
}

bool ClockAlign(uint32_t time) {
    if (s_real || s_now.load() > time) {
        return false;
    }

    s_now = time;
    s_frames = 0;
    return true;
}

void ClockFrame() {
    uint32_t step = ++s_frames % 3 ? 17 : 16;

    if (!s_frequency.QuadPart) {
        QueryPerformanceFrequency(&s_frequency);
        QueryPerformanceCounter(&s_lastFrame);
    }

    // Paced: a frame of the clock is not shorter than a frame of the real one, so that the files the client reads on
    // its other threads come as they do for a player. A frame that took longer (a map being read) is not caught up.
    if (s_paced && !s_real) {
        for (;;) {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            int64_t elapsedMs = (now.QuadPart - s_lastFrame.QuadPart) * 1000 / s_frequency.QuadPart;

            if (elapsedMs >= static_cast<int64_t>(step)) {
                break;
            }

            Sleep(1);
        }

        QueryPerformanceCounter(&s_lastFrame);
    }

    s_now += step;
}
