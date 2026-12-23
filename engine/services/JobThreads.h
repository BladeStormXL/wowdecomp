#ifndef ENGINE_SERVICES_JOBTHREADS_H
#define ENGINE_SERVICES_JOBTHREADS_H

#include <cstdint>
#include <functional>

/**
 * Threads that run work the main thread hands over: turning the bytes of a file into what the client keeps.
 *
 * A job must touch only what it was given. The threads start with the first job.
 */
namespace JobThreads {
    /** Runs the job on one of the threads. Jobs start in the order they were given; with more than one thread a later
     *  job may end first. */
    void Run(std::function<void()> job);

    /** Runs what was given, then ends the threads. A later job starts them again. */
    void Stop();

    uint32_t Count();
}

#endif
