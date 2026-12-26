#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/base/Processor.h"
#include "engine/blizzard-core/threads/ThreadLocalStorage.h"

namespace {
    using Clock = std::chrono::steady_clock;
    using Microseconds = std::chrono::duration<double, std::micro>;

    constexpr uint32_t MOST_ELEMENTS = 400;
    constexpr auto STALL = std::chrono::seconds(10);

    std::atomic<uint64_t> s_loops = 0;

    /** Keeps the processor busy, as an element of a loop does. */
    void Work(double microseconds) {
        const Clock::time_point start = Clock::now();

        while (Microseconds(Clock::now() - start).count() < microseconds) {
        }
    }

    /** The processor time of the whole process, in microseconds. */
    double ReadProcessorTime() {
        FILETIME creation;
        FILETIME exit;
        FILETIME kernel;
        FILETIME user;
        GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user);

        const auto ticks = [](const FILETIME& time) { return (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime; };
        return static_cast<double>(ticks(kernel) + ticks(user)) / 10.0;
    }

    /** Ends the process when no loop has ended for a while: a wake-up was lost. */
    void WatchForStall() {
        std::thread([] {
            uint64_t last = s_loops.load();
            Clock::time_point moved = Clock::now();

            while (true) {
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                const uint64_t loops = s_loops.load();

                if (loops != last) {
                    last = loops;
                    moved = Clock::now();
                } else if (Clock::now() - moved > STALL) {
                    printf("stalled after %llu loops\n", static_cast<unsigned long long>(loops));
                    fflush(stdout);
                    ExitProcess(2);
                }
            }
        }).detach();
    }

    /**
     * Loops of random sizes with random gaps between them, the pool started again now and then: every element must be
     * done once, and the time of a loop is compared with the work in it.
     */
    int Stress(double seconds) {
        std::mt19937 random(1);
        std::vector<std::atomic<uint8_t>> done(MOST_ELEMENTS);
        std::vector<double> ratios;
        uint64_t wrong = 0;
        uint32_t workers = 0;
        const Clock::time_point end = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));

        while (Clock::now() < end) {
            Jobs::Initialize();
            workers = Jobs::GetWorkerCount();

            for (uint32_t loop = 0; loop < 3000 && Clock::now() < end; loop++) {
                const uint32_t count = 1 + random() % MOST_ELEMENTS;
                const uint32_t grain = 1 + random() % 8;
                const double elementWork = random() % 4 == 0 ? 5.0 : 0.3;

                for (uint32_t i = 0; i < count; i++) {
                    done[i] = 0;
                }

                const Clock::time_point start = Clock::now();

                Jobs::For(count, grain, [&](uint32_t begin, uint32_t last) {
                    for (uint32_t i = begin; i < last; i++) {
                        Work(elementWork);
                        done[i]++;
                    }
                });

                ratios.push_back(Microseconds(Clock::now() - start).count() / (count * elementWork + 5.0));

                for (uint32_t i = 0; i < count; i++) {
                    wrong += done[i] != 1;
                }

                s_loops++;

                // The gaps: none, shorter than the spin of a thread, longer than it, and a real sleep.
                switch (random() % 4) {
                    case 0:
                        Work(random() % 8);
                        break;

                    case 1:
                        Work(random() % 60);
                        break;

                    case 2:
                        if (random() % 8 == 0) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(1));
                        }

                        break;

                    default:
                        break;
                }
            }

            Jobs::Shutdown();
            s_loops++;
        }

        std::sort(ratios.begin(), ratios.end());
        double sum = 0.0;

        for (const double ratio : ratios) {
            sum += ratio;
        }

        printf("stress: %u workers, %zu loops, %llu elements done wrong, time of a loop over its work: median %.2f, 99%% %.2f, mean %.2f\n", workers, ratios.size(), static_cast<unsigned long long>(wrong), ratios[ratios.size() / 2], ratios[ratios.size() * 99 / 100], sum / static_cast<double>(ratios.size()));
        return wrong != 0;
    }

    /**
     * Loops with one long block among short ones: the threads that are done with the short ones must sleep while the long
     * one runs, so the processor time of the process stays near the work in the loops.
     */
    int LongBlock() {
        constexpr uint32_t LOOPS = 200;
        constexpr uint32_t BLOCKS = 16;
        constexpr double LONG_WORK = 3000.0;
        constexpr double SHORT_WORK = 50.0;

        Jobs::Initialize();
        const uint32_t workers = Jobs::GetWorkerCount();
        const double before = ReadProcessorTime();
        const Clock::time_point start = Clock::now();

        for (uint32_t loop = 0; loop < LOOPS; loop++) {
            Jobs::For(BLOCKS, 1, [&](uint32_t begin, uint32_t) { Work(begin == 0 ? LONG_WORK : SHORT_WORK); });
            s_loops++;
        }

        const double wall = Microseconds(Clock::now() - start).count();
        const double used = ReadProcessorTime() - before;
        Jobs::Shutdown();

        const double work = LOOPS * (LONG_WORK + (BLOCKS - 1) * SHORT_WORK);
        const bool passed = workers == 0 || used < work * 1.5;
        printf("long block: %u workers, processor time over the work %.2f, time over the work %.2f: %s\n", workers, used / work, wall / work, passed ? "passed" : "FAILED");
        return passed ? 0 : 1;
    }

    /** What a thread keeps for itself: counts how many of its kind live. */
    template <int N>
    struct Kept {
        static inline std::atomic<int32_t> s_alive = 0;
        static inline std::atomic<int32_t> s_made = 0;
        uint32_t m_uses = 0;

        Kept() {
            s_alive++;
            s_made++;
        }

        ~Kept() { s_alive--; }
    };

    /**
     * Threads the client did not start, many of them ending at the same moment: each has values of its own, and none is
     * left once they are joined. Some still run when the process ends, which must not wait for them.
     */
    int ForeignThreads() {
        constexpr int32_t ROUNDS = 40;
        constexpr int32_t THREADS = 48;
        static Blizzard::Thread::LocalObject<Kept<0>> s_first;
        static Blizzard::Thread::LocalObject<Kept<1>> s_second;
        std::atomic<int32_t> shared = 0;

        const auto use = [&shared] {
            for (uint32_t i = 0; i < 3; i++) {
                shared += static_cast<Kept<0>&>(s_first).m_uses++ != i;
                shared += static_cast<Kept<1>&>(s_second).m_uses++ != i;
            }
        };
        // The slots are made by one thread, as the first use of each by several at once is not what is checked here.
        use();

        for (int32_t round = 0; round < ROUNDS; round++) {
            std::vector<std::thread> threads;

            for (int32_t i = 0; i < THREADS; i++) {
                threads.emplace_back(use);
            }

            for (std::thread& thread : threads) {
                thread.join();
            }

            s_loops++;
        }

        const int32_t left = Kept<0>::s_alive + Kept<1>::s_alive - 2;
        const bool passed = left == 0 && shared == 0 && Kept<0>::s_made == ROUNDS * THREADS + 1 && Kept<1>::s_made == ROUNDS * THREADS + 1;
        printf("foreign threads: %d values left, %d shared: %s\n", left, shared.load(), passed ? "passed" : "FAILED");

        for (int32_t i = 0; i < THREADS; i++) {
            std::thread([] {
                static_cast<Kept<0>&>(s_first).m_uses++;
                std::this_thread::sleep_for(std::chrono::hours(1));
            }).detach();
        }

        return passed ? 0 : 1;
    }
}

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 10.0;

    printf("%s\n", Processor::Describe().c_str());
    WatchForStall();

    int failed = LongBlock();
    failed += Stress(seconds);
    failed += ForeignThreads();

    printf(failed ? "FAILED\n" : "all checks passed\n");
    fflush(stdout);
    return failed;
}
