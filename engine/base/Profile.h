#ifndef ENGINE_SOURCE_BASE_PROFILE_H
#define ENGINE_SOURCE_BASE_PROFILE_H

// Frame profiling. These macros are the only way the client talks to the profiler: with WOWDECOMP_PROFILING they
// are Tracy zones, plots and marks, without it they expand to nothing.
//
// PROFILE_ZONE()                     times the enclosing scope, under the function's name
// PROFILE_ZONE_N("name")             the same, under a name; one zone per scope
// PROFILE_ZONE_STR(str)              attaches a string to the zone of the current scope (an event, a frame name)
// PROFILE_ZONE_VALUE(number)         attaches a number to it (a message id)
// PROFILE_PLOT("name", value)        one point of a curve
// PROFILE_COUNTER(name)              a static counter that only exists in profiling builds; no semicolon after it
// PROFILE_COUNT(name)                adds one to it; PROFILE_COUNT_IF(name, condition) when the condition holds
// PROFILE_PLOT_COUNTER("name", name) plots the counter and resets it
// PROFILE_FRAME()                    end of a frame
// PROFILE_THREAD(name)               names the calling thread

#if defined(WOWDECOMP_PROFILING)

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <tracy/Tracy.hpp>
#include <common/TracySystem.hpp>

#define PROFILE_ZONE() ZoneScoped
#define PROFILE_ZONE_N(name) ZoneScopedN(name)
#define PROFILE_ZONE_STR(text) do { const char* profileText = (text); if (profileText) { ZoneText(profileText, strlen(profileText)); } } while (0)
#define PROFILE_ZONE_VALUE(value) ZoneValue(static_cast<uint64_t>(value))
#define PROFILE_PLOT(name, value) TracyPlot(name, static_cast<int64_t>(value))
#define PROFILE_COUNTER(name) static int64_t name = 0;
#define PROFILE_COUNT(name) ++name
#define PROFILE_COUNT_IF(name, condition) do { if (condition) { ++name; } } while (0)
#define PROFILE_PLOT_COUNTER(plot, name) do { TracyPlot(plot, name); name = 0; } while (0)
#define PROFILE_FRAME() FrameMark
#define PROFILE_THREAD(name) tracy::SetThreadName(name)

#else

#define PROFILE_ZONE()
#define PROFILE_ZONE_N(name)
#define PROFILE_ZONE_STR(text)
#define PROFILE_ZONE_VALUE(value)
#define PROFILE_PLOT(name, value)
#define PROFILE_COUNTER(name)
#define PROFILE_COUNT(name)
#define PROFILE_COUNT_IF(name, condition)
#define PROFILE_PLOT_COUNTER(plot, name)
#define PROFILE_FRAME()
#define PROFILE_THREAD(name)

#endif

#endif
