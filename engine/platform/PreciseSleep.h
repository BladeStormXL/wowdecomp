#ifndef ENGINE_SOURCE_OS_PRECISESLEEP_H
#define ENGINE_SOURCE_OS_PRECISESLEEP_H

#include <cstdint>

/**
 * A clock that never goes back, in nanoseconds from an unspecified moment.
 */
uint64_t OsGetTimeNs();

/**
 * Sleeps until a moment of OsGetTimeNs(), to a few microseconds. The thread waits on a timer for most of the time, then
 * spins for the little a timer may be late. For one thread only: the timer is shared.
 *
 * @param deadline  returns at once when it is past
 */
void OsSleepUntilNs(uint64_t deadline);

#endif
