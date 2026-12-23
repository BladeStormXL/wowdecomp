#ifndef ENGINE_SOURCE_BASE_JOBS_H
#define ENGINE_SOURCE_BASE_JOBS_H

#include <cstdint>
#include <type_traits>

/**
 * Work of a frame spread over the processor: a fixed pool of threads, and loops they run together with their caller.
 *
 * A loop is cut into blocks that the threads take from a shared counter, so a slow block does not hold the others back.
 * The caller works too, and leaves once every block is done. It never waits for a thread that has not started on the
 * loop: on a busy or small machine it does the work alone, at the price of the wake-ups.
 *
 * What a loop's function may do:
 * - It writes only what belongs to its own elements. Two elements may run at the same time, in any order, so what depends
 *   on the order (lists, random numbers of a shared sequence, sums) is done before or after, by the caller.
 * - It does not call the game, the graphics device, nor what allocates in a known order. JOBS_ASSERT_SERIAL() guards such
 *   functions in debug-feature builds. One function of the device is made for the loops: CGxDevice::PlaceBonesEarly.
 */
namespace Jobs {
    typedef void (*RangeFunc)(void* context, uint32_t begin, uint32_t end);

    /**
     * Starts the threads: as many as Processor::GetWorkerCount() says, which follows the layout of the cores this process
     * may use, the setting that caps it, and the environment variable WOW_JOB_WORKERS (0: every loop runs on its
     * caller). They have the property context of the caller. Without it, or once stopped, the loops still run, on their
     * caller.
     */
    void Initialize();

    /** Stops the threads and waits for their end. No loop may be running. */
    void Shutdown();

    uint32_t GetWorkerCount();

    /**
     * Calls func(context, begin, end) on blocks of up to `grain` elements that cover 0 to count, and returns when all are
     * done. Allocates nothing. A loop of one block, or started while another one runs (from inside it, or from another
     * thread), runs on its caller.
     *
     * The blocks are the same whatever the number of threads, and a loop wakes only the threads its work pays for: one for
     * each 20 microseconds, from what an element cost in its last run. What a loop computes must not depend on either.
     *
     * A thread on a slow core takes fewer blocks from the counter and no share is set aside for it. The caller waits for
     * it at the end for one block at most, so a block is kept to some microseconds on a fast core.
     *
     * @param grain elements in a block: enough for some microseconds of work, few enough to share it evenly
     */
    void ForRange(uint32_t count, uint32_t grain, RangeFunc func, void* context);

    /** ForRange with a callable: func(begin, end). */
    template <class F>
    void For(uint32_t count, uint32_t grain, F&& func) {
        typedef std::remove_reference_t<F> Func;
        ForRange(count, grain, [](void* context, uint32_t begin, uint32_t end) { (*static_cast<Func*>(context))(begin, end); }, const_cast<void*>(static_cast<const void*>(&func)));
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    /** Stops the client when the calling thread is inside a loop. */
    void AssertSerial(const char* filename, int32_t linenumber);
#endif
}

/** Marks what the loops must never reach. Costs nothing without the debug features. */
#ifdef WOWDECOMP_DEBUG_FEATURES
#define JOBS_ASSERT_SERIAL() Jobs::AssertSerial(__FILE__, __LINE__)
#else
#define JOBS_ASSERT_SERIAL() ((void)0)
#endif

#endif
