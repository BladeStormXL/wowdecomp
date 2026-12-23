#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
#include <xmmintrin.h>
#include "engine/base/Jobs.h"
#include "engine/base/Processor.h"
#include "engine/base/Profile.h"
#include "engine/base/Prop.h"
#include "engine/storm/storm.h"
#include "engine/storm/SLock.h"
#include "engine/storm/SThread.h"

namespace {
    // How long a thread looks for the next loop before it sleeps: the loops of a frame follow each other closely, and
    // waking a thread costs its caller more than this.
    constexpr int64_t IDLE_SPIN_NS = 3000;
    // How long the caller looks for the end of the last blocks before it sleeps: a block is some microseconds of work.
    constexpr int64_t WAIT_SPIN_NS = 30000;
    // The clock is read once in that many pauses, whose own length goes from 10 to 140 cycles with the processor.
    constexpr uint32_t PAUSES_BETWEEN_CLOCKS = 8;

    // Work that pays for one more thread: under it, waking the thread and waiting for it cost more than it saves.
    constexpr int64_t WORK_FOR_A_THREAD_NS = 20000;

    // Threads that each woken thread wakes in turn, for the caller not to pay for all.
    constexpr uint32_t WAKES = 3;

    // The state of the loop: whether threads may still join it, whether its caller sleeps until the last one leaves, and
    // how many are inside.
    constexpr uint32_t STATE_OPEN = 0x80000000;
    constexpr uint32_t STATE_WAITED = 0x40000000;
    constexpr uint32_t STATE_INSIDE_MASK = 0x3FFFFFFF;

    constexpr int32_t MOST_THREADS = 0x7FFF;

    // The cost of an element is kept in parts of a clock, for elements shorter than one.
    constexpr int64_t COST_PARTS = 1024;
    constexpr int64_t COST_UNKNOWN = -1;

    /**
     * What an element cost in the last run of a loop, all threads together. A loop is known by its function. The cost
     * is the one of an element, not of the run: a scene of a thousand models after one of ten is given its threads at
     * once.
     */
    struct Site {
        std::atomic<Jobs::RangeFunc> func = nullptr;
        std::atomic<int64_t> elementCost = COST_UNKNOWN;
    };

    struct Pool {
        std::vector<SThread> threads;
        HPROPCONTEXT propContext = nullptr;
        std::atomic<bool> exit = false;

        int64_t clocksPerSecond = 1;
        // Zero where spinning would take the processor of the thread it waits for.
        int64_t idleSpinClocks = 0;
        int64_t waitSpinClocks = 0;

        // Written by the caller while no thread is inside; a thread that joined reads them.
        Jobs::RangeFunc func = nullptr;
        void* context = nullptr;
        uint32_t grain = 1;
        uint32_t floatControl = 0;

        // Written by the caller of a loop only, as one loop runs at a time.
        std::array<Site, 64> sites;

        /// One loop at a time.
        std::atomic<bool> busy = false;
        alignas(64) std::atomic<uint32_t> state = 0;
        /// Read by the threads that look for work too, before they join.
        std::atomic<uint32_t> count = 0;
        /// The first element nobody took.
        alignas(64) std::atomic<uint32_t> next = 0;
        /// Threads of this loop still to be woken.
        std::atomic<int32_t> toWake = 0;
        /// The time the threads other than the caller spent in the blocks of this loop.
        std::atomic<int64_t> workClocks = 0;
        /// Threads asleep, or about to be: each one taken off this number is owed one count of the semaphore.
        alignas(64) std::atomic<uint32_t> sleeping = 0;
        SSemaphore wake = SSemaphore(0, MOST_THREADS);
        SEvent done = SEvent(0, 0);
    };

    Pool s_pool;

#ifdef WOWDECOMP_DEBUG_FEATURES
    thread_local uint32_t s_inside;
#endif

    int64_t ReadClock() {
        LARGE_INTEGER clock;
        QueryPerformanceCounter(&clock);
        return clock.QuadPart;
    }

    /** Pauses until `done` says so or the time is over; a time of zero does not even ask. */
    template <class Done>
    bool SpinUntil(int64_t clocks, Done&& done) {
        if (!clocks) {
            return false;
        }

        const int64_t end = ReadClock() + clocks;

        for (uint32_t pauses = 1;; pauses++) {
            if (done()) {
                return true;
            }

            if (pauses % PAUSES_BETWEEN_CLOCKS == 0 && ReadClock() >= end) {
                return false;
            }

            _mm_pause();
        }
    }

    /** @return the time spent in the blocks */
    int64_t RunBlocks(Pool& pool) {
#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside++;
#endif

        const int64_t start = ReadClock();
        const uint32_t count = pool.count.load(std::memory_order_relaxed);

        while (true) {
            const uint32_t begin = pool.next.fetch_add(pool.grain, std::memory_order_relaxed);

            if (begin >= count) {
                break;
            }

            pool.func(pool.context, begin, begin + std::min(count - begin, pool.grain));
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside--;
#endif

        return ReadClock() - start;
    }

    /** Wakes some of the threads this loop still wants. */
    void Wake(Pool& pool) {
        int32_t left = pool.toWake.load(std::memory_order_relaxed);
        int32_t taken;

        do {
            if (left <= 0) {
                return;
            }

            taken = std::min(left, static_cast<int32_t>(WAKES));
        } while (!pool.toWake.compare_exchange_weak(left, left - taken, std::memory_order_relaxed));

        uint32_t sleeping = pool.sleeping.load();
        uint32_t count;

        do {
            count = std::min(sleeping, static_cast<uint32_t>(taken));

            if (!count) {
                return;
            }
        } while (!pool.sleeping.compare_exchange_weak(sleeping, sleeping - count));

        pool.wake.Signal(count);
    }

    bool HasBlocksLeft(const Pool& pool) {
        return (pool.state.load(std::memory_order_relaxed) & STATE_OPEN) && pool.next.load(std::memory_order_relaxed) < pool.count.load(std::memory_order_relaxed);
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
            pool.workClocks.fetch_add(RunBlocks(pool), std::memory_order_relaxed);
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
        // An open loop with no block left is no work: going back for it would keep a processor from its caller, who is
        // in the last block. The loop after that one counts this thread, which was asleep to it before it opened.
        if (((pool.state.load() & STATE_OPEN) && pool.next.load() < pool.count.load()) || pool.exit.load()) {
            uint32_t sleeping = pool.sleeping.load();

            while (sleeping) {
                if (pool.sleeping.compare_exchange_weak(sleeping, sleeping - 1)) {
                    return;
                }
            }
        }

        pool.wake.Wait(0xFFFFFFFF);
    }

    /**
     * Asks the system not to treat the calling thread as background work: it would then run it slowly or on the slow
     * cores, and the caller of a loop waits for its last block.
     */
    void KeepThreadFast() {
        // Windows 8 and later; the question itself, Windows 10.
        using SetThreadInformationFunction = BOOL (WINAPI*)(HANDLE, THREAD_INFORMATION_CLASS, void*, DWORD);
        const auto setThreadInformation = reinterpret_cast<SetThreadInformationFunction>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetThreadInformation")));

        if (setThreadInformation) {
            THREAD_POWER_THROTTLING_STATE state = {};
            state.Version = THREAD_POWER_THROTTLING_CURRENT_VERSION;
            state.ControlMask = THREAD_POWER_THROTTLING_EXECUTION_SPEED;
            state.StateMask = 0;
            setThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &state, sizeof(state));
        }
    }

    uint32_t STORMAPI ThreadProc(void* param) {
        Pool& pool = *static_cast<Pool*>(param);
        PropSelectContext(pool.propContext);
        KeepThreadFast();

        while (!pool.exit.load()) {
            // A closed loop whose blocks are all taken stays open for a moment: joining it again is harmless.
            if (HasBlocksLeft(pool) && Join(pool)) {
                continue;
            }

            const bool found = SpinUntil(pool.idleSpinClocks, [&pool] { return HasBlocksLeft(pool) || pool.exit.load(std::memory_order_relaxed); });

            if (!found) {
                Sleep(pool);
            }
        }

        return 0;
    }

    void RunAlone(uint32_t count, uint32_t grain, Jobs::RangeFunc func, void* context) {
#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside++;
#endif

        for (uint32_t begin = 0; begin < count;) {
            const uint32_t end = count - begin < grain ? count : begin + grain;
            func(context, begin, end);
            begin = end;
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        s_inside--;
#endif
    }

    /** The place of a loop in the table; two loops that fall on the same place take turns at it. */
    Site& FindSite(Pool& pool, Jobs::RangeFunc func) {
        Site& site = pool.sites[(reinterpret_cast<uintptr_t>(func) >> 4) % pool.sites.size()];

        if (site.func.load(std::memory_order_relaxed) != func) {
            site.func.store(func, std::memory_order_relaxed);
            // Not measured yet: worth every thread, to be measured with them.
            site.elementCost.store(COST_UNKNOWN, std::memory_order_relaxed);
        }

        return site;
    }
}

void Jobs::Initialize() {
    Pool& pool = s_pool;

    if (!pool.threads.empty()) {
        return;
    }

    const uint32_t count = std::min<uint32_t>(Processor::GetWorkerCount(), MOST_THREADS);

    LARGE_INTEGER clocksPerSecond;
    QueryPerformanceFrequency(&clocksPerSecond);
    pool.clocksPerSecond = std::max<int64_t>(clocksPerSecond.QuadPart, 1);

    // With one or two processors, a thread that spins holds the processor of the thread it waits for.
    const bool spin = Processor::GetProcessorCount() > 2;
    pool.idleSpinClocks = spin ? IDLE_SPIN_NS * pool.clocksPerSecond / 1000000000 : 0;
    pool.waitSpinClocks = spin ? WAIT_SPIN_NS * pool.clocksPerSecond / 1000000000 : 0;

    pool.exit = false;
    pool.propContext = PropGetSelectedContext();
    pool.threads = std::vector<SThread>(count);

    for (uint32_t i = 0; i < count; i++) {
        if (!SThread::Create(ThreadProc, &pool, pool.threads[i], const_cast<char*>("Jobs"), 0)) {
            pool.threads.resize(i);
            break;
        }
    }
}

void Jobs::Shutdown() {
    Pool& pool = s_pool;
    pool.exit = true;

    // A thread that counted itself asleep is owed a wake-up; the others see the exit first.
    const uint32_t sleeping = pool.sleeping.exchange(0);

    if (sleeping) {
        pool.wake.Signal(sleeping);
    }

    for (SThread& thread : pool.threads) {
        thread.Wait(0xFFFFFFFF);
        thread.Close();
    }

    pool.threads.clear();
}

uint32_t Jobs::GetWorkerCount() {
    return static_cast<uint32_t>(s_pool.threads.size());
}

void Jobs::ForRange(uint32_t count, uint32_t grain, RangeFunc func, void* context) {
    Pool& pool = s_pool;

    if (!grain) {
        grain = 1;
    }

    if (count <= grain || pool.threads.empty() || pool.busy.exchange(true, std::memory_order_acquire)) {
        RunAlone(count, grain, func, context);
        return;
    }

    // As many threads as the work of the last run pays for, the caller being the first.
    Site& site = FindSite(pool, func);
    const int64_t elementCost = site.elementCost.load(std::memory_order_relaxed);
    const int64_t clocksForAThread = std::max<int64_t>(WORK_FOR_A_THREAD_NS * pool.clocksPerSecond / 1000000000, 1);
    const int64_t most = static_cast<int64_t>(std::min<size_t>((count - 1) / grain, pool.threads.size()));
    // The division comes first: a long element times a large count would not fit.
    const int64_t paidFor = elementCost == COST_UNKNOWN ? most : (elementCost / clocksForAThread) * count / COST_PARTS + (elementCost % clocksForAThread) * count / COST_PARTS / clocksForAThread;
    const uint32_t wanted = static_cast<uint32_t>(std::min(paidFor, most));

    pool.func = func;
    pool.context = context;
    pool.count.store(count, std::memory_order_relaxed);
    pool.grain = grain;
    pool.floatControl = _mm_getcsr();
    pool.next.store(0, std::memory_order_relaxed);
    pool.workClocks.store(0, std::memory_order_relaxed);
    pool.toWake.store(static_cast<int32_t>(wanted), std::memory_order_relaxed);

    // Opens the loop. Sequentially consistent, as is the count of the threads asleep: either Wake sees a thread that goes
    // to sleep, or this thread sees the loop.
    pool.state.store(STATE_OPEN);
    Wake(pool);
    const int64_t ownClocks = RunBlocks(pool);

    // Nobody joins any more: what is left belongs to the threads inside.
    uint32_t inside = pool.state.fetch_and(~STATE_OPEN) & STATE_INSIDE_MASK;

    if (inside) {
        SpinUntil(pool.waitSpinClocks, [&pool] { return !(pool.state.load(std::memory_order_acquire) & STATE_INSIDE_MASK); });
        inside = pool.state.load(std::memory_order_acquire) & STATE_INSIDE_MASK;
    }

    if (inside) {
        PROFILE_ZONE_N("Wait for the jobs");

        if (pool.state.fetch_or(STATE_WAITED) & STATE_INSIDE_MASK) {
            pool.done.Wait(0xFFFFFFFF);
        }

        pool.state.store(0);
    }

    site.elementCost.store((ownClocks + pool.workClocks.load(std::memory_order_relaxed)) * COST_PARTS / count, std::memory_order_relaxed);
    pool.busy.store(false, std::memory_order_release);
}

#ifdef WOWDECOMP_DEBUG_FEATURES
void Jobs::AssertSerial(const char* filename, int32_t linenumber) {
    if (s_inside) {
        SErrDisplayError(STORM_ERROR_ASSERTION, filename, linenumber, "not inside a loop of Jobs", 0, 1, 0x11111111);
    }
}
#endif
