#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <xmmintrin.h>
#include "Engine/Source/Base/Jobs.h"
#include "Engine/Source/Base/Profile.h"
#include "Engine/Source/Base/Prop.h"
#include "Engine/Source/Os/System.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Storm/Source/SLock.h"
#include "Engine/Source/Storm/Source/SThread.h"

namespace {
    const uint32_t MAX_WORKERS = 31;

    // How long a thread looks for the next loop before it sleeps: the loops of a frame follow each other closely, and
    // waking a thread costs its caller microseconds.
    const uint32_t IDLE_SPINS = 200;
    // How long the caller looks for the end of the last blocks before it sleeps.
    const uint32_t WAIT_SPINS = 2000;

    // Threads that each woken thread wakes in turn, for the caller not to pay for all.
    const uint32_t WAKES = 3;

    // The state of the loop: whether threads may still join it, whether its caller sleeps until the last one leaves, and
    // how many are inside.
    const uint32_t STATE_OPEN = 0x80000000;
    const uint32_t STATE_WAITED = 0x40000000;
    const uint32_t STATE_INSIDE_MASK = 0x3FFFFFFF;

    struct Pool {
        SThread threads[MAX_WORKERS];
        uint32_t threadCount = 0;
        HPROPCONTEXT propContext = nullptr;
        std::atomic<bool> exit = false;

        // Written by the caller while no thread is inside; a thread that joined reads them.
        Jobs::RangeFunc func = nullptr;
        void* context = nullptr;
        uint32_t grain = 1;
        uint32_t floatControl = 0;

        /// One loop at a time.
        std::atomic<bool> busy = false;
        alignas(64) std::atomic<uint32_t> state = 0;
        /// Read by the threads that look for work too, before they join.
        std::atomic<uint32_t> count = 0;
        /// The first element nobody took.
        alignas(64) std::atomic<uint32_t> next = 0;
        /// Threads of this loop still to be woken.
        std::atomic<int32_t> toWake = 0;
        /// Threads asleep, or about to be: each one taken off this number is owed one count of the semaphore.
        alignas(64) std::atomic<uint32_t> sleeping = 0;
        SSemaphore wake = SSemaphore(0, MAX_WORKERS);
        SEvent done = SEvent(0, 0);
    };

    Pool s_pool;

#ifdef WOWDECOMP_DEBUG_FEATURES
    thread_local uint32_t s_inside;
#endif

    void RunBlocks(Pool& pool) {
#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside++;
#endif

        const uint32_t count = pool.count.load(std::memory_order_relaxed);

        while (true) {
            uint32_t begin = pool.next.fetch_add(pool.grain, std::memory_order_relaxed);

            if (begin >= count) {
                break;
            }

            uint32_t left = count - begin;
            pool.func(pool.context, begin, begin + (left < pool.grain ? left : pool.grain));
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside--;
#endif
    }

    /** Wakes some of the threads this loop still wants. */
    void Wake(Pool& pool) {
        int32_t left = pool.toWake.load(std::memory_order_relaxed);
        int32_t taken;

        do {
            if (left <= 0) {
                return;
            }

            taken = left < static_cast<int32_t>(WAKES) ? left : static_cast<int32_t>(WAKES);
        } while (!pool.toWake.compare_exchange_weak(left, left - taken, std::memory_order_relaxed));

        uint32_t sleeping = pool.sleeping.load();
        uint32_t count;

        do {
            count = sleeping < static_cast<uint32_t>(taken) ? sleeping : static_cast<uint32_t>(taken);

            if (!count) {
                return;
            }
        } while (!pool.sleeping.compare_exchange_weak(sleeping, sleeping - count));

        pool.wake.Signal(count);
    }

    /** Works on the loop that is open, if any. */
    bool Join(Pool& pool) {
        uint32_t state = pool.state.load();

        do {
            if (!(state & STATE_OPEN)) {
                return false;
            }
        } while (!pool.state.compare_exchange_weak(state, state + 1));

        if (pool.next.load(std::memory_order_relaxed) < pool.count.load(std::memory_order_relaxed)) {
            PROFILE_ZONE_N("Jobs");
            Wake(pool);
            _mm_setcsr(pool.floatControl);
            RunBlocks(pool);
        }

        if (pool.state.fetch_sub(1) == (STATE_WAITED | 1)) {
            pool.done.Set();
        }

        return true;
    }

    /** Sleeps until a loop wants this thread. */
    void Sleep(Pool& pool) {
        pool.sleeping.fetch_add(1);

        // A loop opened meanwhile did not count this thread: it goes back to work, unless a wake-up is already on its way.
        if ((pool.state.load() & STATE_OPEN) || pool.exit.load()) {
            uint32_t sleeping = pool.sleeping.load();

            while (sleeping) {
                if (pool.sleeping.compare_exchange_weak(sleeping, sleeping - 1)) {
                    return;
                }
            }
        }

        pool.wake.Wait(0xFFFFFFFF);
    }

    uint32_t STORMAPI ThreadProc(void* param) {
        Pool& pool = *static_cast<Pool*>(param);
        PropSelectContext(pool.propContext);

        while (!pool.exit.load()) {
            uint32_t spins = 0;

            // A closed loop whose blocks are all taken stays open for a moment: joining it again is harmless.
            while (spins < IDLE_SPINS && !pool.exit.load(std::memory_order_relaxed)) {
                if ((pool.state.load(std::memory_order_relaxed) & STATE_OPEN) && pool.next.load(std::memory_order_relaxed) < pool.count.load(std::memory_order_relaxed) && Join(pool)) {
                    spins = 0;
                } else {
                    _mm_pause();
                    spins++;
                }
            }

            Sleep(pool);
        }

        return 0;
    }

    void RunAlone(uint32_t count, uint32_t grain, Jobs::RangeFunc func, void* context) {
#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside++;
#endif

        for (uint32_t begin = 0; begin < count;) {
            uint32_t end = count - begin < grain ? count : begin + grain;
            func(context, begin, end);
            begin = end;
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside--;
#endif
    }
}

/**
 * One thread less than the processor has cores, up to seven. The second thread of a core adds little to such loops, and a
 * pool as wide as the machine meets every other program: the caller then waits for a thread put aside in the middle of a
 * block. Seven do the loops of a frame as fast as fifteen, with fewer threads to wake and to wait for.
 */
static uint32_t GetDefaultWorkers() {
    uint32_t processors = OsGetNumberOfProcessors();
    uint32_t cores = 0;

    // Two processors on one core are still worth a second thread.
    SYSTEM_LOGICAL_PROCESSOR_INFORMATION info[256];
    DWORD size = sizeof(info);

    if (GetLogicalProcessorInformation(info, &size)) {
        for (uint32_t i = 0; i < size / sizeof(info[0]); i++) {
            cores += info[i].Relationship == RelationProcessorCore;
        }
    }

    if (cores < 2) {
        cores = processors;
    }

    const uint32_t enough = 7;
    return cores > enough ? enough : cores ? cores - 1 : 0;
}

void Jobs::Initialize() {
    Pool& pool = s_pool;

    if (pool.threadCount) {
        return;
    }

    uint32_t count = GetDefaultWorkers();
    char value[16];

    if (GetEnvironmentVariableA("WOW_JOB_WORKERS", value, sizeof(value))) {
        count = strtoul(value, nullptr, 10);
    }

    if (count > MAX_WORKERS) {
        count = MAX_WORKERS;
    }

    pool.exit = false;
    pool.propContext = PropGetSelectedContext();

    for (uint32_t i = 0; i < count; i++) {
        if (!SThread::Create(ThreadProc, &pool, pool.threads[i], const_cast<char*>("Jobs"), 0)) {
            break;
        }

        pool.threadCount++;
    }
}

void Jobs::Shutdown() {
    Pool& pool = s_pool;
    pool.exit = true;

    // A thread that counted itself asleep is owed a wake-up; the others see the exit first.
    uint32_t sleeping = pool.sleeping.exchange(0);

    if (sleeping) {
        pool.wake.Signal(sleeping);
    }

    for (uint32_t i = 0; i < pool.threadCount; i++) {
        pool.threads[i].Wait(0xFFFFFFFF);
        pool.threads[i].Close();
    }

    pool.threadCount = 0;
}

uint32_t Jobs::GetWorkerCount() {
    return s_pool.threadCount;
}

void Jobs::ForRange(uint32_t count, uint32_t grain, RangeFunc func, void* context) {
    Pool& pool = s_pool;

    if (!grain) {
        grain = 1;
    }

    if (count <= grain || !pool.threadCount || pool.busy.exchange(true, std::memory_order_acquire)) {
        RunAlone(count, grain, func, context);
        return;
    }

    pool.func = func;
    pool.context = context;
    pool.count.store(count, std::memory_order_relaxed);
    pool.grain = grain;
    pool.floatControl = _mm_getcsr();
    pool.next.store(0, std::memory_order_relaxed);

    uint32_t blocks = (count - 1) / grain;
    pool.toWake.store(static_cast<int32_t>(blocks < pool.threadCount ? blocks : pool.threadCount), std::memory_order_relaxed);

    // Opens the loop. Sequentially consistent, as is the count of the threads asleep: either Wake sees a thread that goes
    // to sleep, or this thread sees the loop.
    pool.state.store(STATE_OPEN);
    Wake(pool);
    RunBlocks(pool);

    // Nobody joins any more: what is left belongs to the threads inside.
    uint32_t inside = pool.state.fetch_and(~STATE_OPEN) & STATE_INSIDE_MASK;

    for (uint32_t i = 0; inside && i < WAIT_SPINS; i++) {
        _mm_pause();
        inside = pool.state.load(std::memory_order_acquire) & STATE_INSIDE_MASK;
    }

    if (inside) {
        PROFILE_ZONE_N("Wait for the jobs");

        if (pool.state.fetch_or(STATE_WAITED) & STATE_INSIDE_MASK) {
            pool.done.Wait(0xFFFFFFFF);
        }

        pool.state.store(0);
    }

    pool.busy.store(false, std::memory_order_release);
}

#ifdef WOWDECOMP_DEBUG_FEATURES
void Jobs::AssertSerial(const char* filename, int32_t linenumber) {
    if (s_inside) {
        SErrDisplayError(STORM_ERROR_ASSERTION, filename, linenumber, "not inside a loop of Jobs", 0, 1, 0x11111111);
    }
}
#endif
