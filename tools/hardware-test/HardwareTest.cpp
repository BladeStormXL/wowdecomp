#include <cstdint>
#include <cstdio>
#include <vector>
#include "game/app/console/HardwareChoice.h"

namespace {
    int s_failed = 0;

    void Check(bool passed, const char* what, int line) {
        if (!passed) {
            s_failed++;
            printf("line %d failed: %s\n", line, what);
        }
    }
}

#define CHECK(condition) Check((condition), #condition, __LINE__)

static void TestRefreshRate() {
    using HardwareChoice::NearestRefreshRate;

    // A 4K screen that also has film rates: the lowest is never the answer to a rate it lacks.
    const std::vector<uint32_t> television = { 23, 24, 25, 29, 30, 50, 59, 60 };
    CHECK(NearestRefreshRate(television, 75) == 60);
    CHECK(NearestRefreshRate(television, 60) == 60);
    CHECK(NearestRefreshRate(television, 144) == 60);

    const std::vector<uint32_t> fast = { 60, 100, 120, 144, 165 };
    CHECK(NearestRefreshRate(fast, 75) == 60);
    CHECK(NearestRefreshRate(fast, 240) == 165);
    CHECK(NearestRefreshRate(fast, 143) == 144);
    // As near on both sides: the higher.
    CHECK(NearestRefreshRate(fast, 80) == 100);
    CHECK(NearestRefreshRate(fast, 110) == 120);

    // The driver gives 59 for 59.94 Hz and the settings ask for 60.
    CHECK(NearestRefreshRate({ 59, 74 }, 60) == 59);
    CHECK(NearestRefreshRate({ 74 }, 75) == 74);
    CHECK(NearestRefreshRate({ 60, 60, 60 }, 0) == 60);
    CHECK(NearestRefreshRate({}, 60) == 0);
}

static void TestProcessorClass() {
    using HardwareChoice::IsSlowProcessor;

    // A laptop sold at 1.1 GHz with four cores, and a desktop whose name gives no speed.
    CHECK(!IsSlowProcessor(8, 1100));
    CHECK(!IsSlowProcessor(32, 4300));
    CHECK(!IsSlowProcessor(4, 1300));
    CHECK(!IsSlowProcessor(2, 2400));
    CHECK(!IsSlowProcessor(2, 0));
    CHECK(IsSlowProcessor(2, 1100));
    CHECK(IsSlowProcessor(1, 1500));
}

int main() {
    TestRefreshRate();
    TestProcessorClass();

    printf(s_failed ? "%d checks failed\n" : "all checks passed\n", s_failed);
    return s_failed;
}
