#ifndef TOOLS_RENDERBENCH_CLOCK_H
#define TOOLS_RENDERBENCH_CLOCK_H

#include <cstdint>

/**
 * The world's clock and random numbers, fixed for the scenes to be the same from one run to the next.
 *
 * The engine reads its clock with OsGetAsyncTimeMs and draws random numbers with the C runtime's rand; the linker sends
 * both here (CMakeLists.txt). The clock is the world's only on the thread and for the time of a ClockScope (a frame of
 * the world): the events, the file threads and the devices keep the real one.
 */

/** The world's time in milliseconds, moved by ClockAdvance only. */
uint32_t ClockGet();
void ClockSet(uint32_t ms);
void ClockAdvance(uint32_t ms);

/** While alive, this thread reads the world's clock. */
class ClockScope {
    public:
    ClockScope();
    ~ClockScope();
};

/**
 * From now on rand gives always the same number: the models take theirs in the order their files came in, which changes
 * from one run to the next. After the start-up, which fills tables of noise with it.
 */
void ClockFixRandom();

/** Seconds of the real clock, for the measures. */
double ClockRealSeconds();

#endif
