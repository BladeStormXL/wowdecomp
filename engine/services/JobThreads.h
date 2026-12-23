#ifndef ENGINE_SERVICES_JOBTHREADS_H
#define ENGINE_SERVICES_JOBTHREADS_H

#include <cstdint>
#include <functional>

/**
 * Threads that run work the main thread hands over: turning the bytes of a file into what the client keeps.
 *
 * A job must touch only what it was given. There are as many threads as the processor has to spare beside the main
 * thread and the file thread, and at least one; they start with the first job.
 */
namespace JobThreads {
    /** Runs the job on one of the threads, jobs in the order they were given. */
    void Run(std::function<void()> job);

    /** Runs what was given, then ends the threads. A later job starts them again. */
    void Stop();

    uint32_t Count();
}

#endif
