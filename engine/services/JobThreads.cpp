#include "engine/services/JobThreads.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>
#include "engine/base/Processor.h"
#include "engine/storm/SThread.h"

namespace {
    struct Pool {
        std::mutex lock;
        std::condition_variable wake;
        std::deque<std::function<void()>> jobs;
        std::vector<std::unique_ptr<SThread>> threads;
        bool stopping = false;

        void Work() {
            std::unique_lock<std::mutex> held(this->lock);

            while (true) {
                this->wake.wait(held, [this] { return this->stopping || !this->jobs.empty(); });

                if (this->jobs.empty()) {
                    return;
                }

                std::function<void()> job = std::move(this->jobs.front());
                this->jobs.pop_front();
                held.unlock();
                job();
                held.lock();
            }
        }
    };

    // Never destroyed: a thread may still be in it when the program's statics go.
    Pool& ThePool() {
        static Pool* pool = new Pool();
        return *pool;
    }

    uint32_t STORMAPI ThreadProc(void* param) {
        static_cast<Pool*>(param)->Work();
        return 0;
    }
}

uint32_t JobThreads::Count() {
    // Most jobs take some hundredths of a millisecond, far less than the read before them. The longest ones make a whole
    // model, its skin or its skeleton, some milliseconds for a character of a newer file, or the squares of the ground
    // (TerrainSquares.h), up to about two milliseconds in one go, which end early when the main thread waits for a file:
    // one thread keeps up.
    constexpr uint32_t NEEDED = 1;
    return std::max<uint32_t>(1, std::min(NEEDED, Processor::GetBackgroundThreadCount()));
}

void JobThreads::Run(std::function<void()> job) {
    Pool& pool = ThePool();
    bool noThread = false;

    {
        std::lock_guard<std::mutex> held(pool.lock);
        pool.jobs.push_back(std::move(job));

        if (pool.threads.empty()) {
            pool.stopping = false;
            const uint32_t count = JobThreads::Count();

            for (uint32_t i = 0; i < count; i++) {
                pool.threads.push_back(std::make_unique<SThread>());

                if (!SThread::Create(ThreadProc, &pool, *pool.threads.back(), const_cast<char*>("JobThread"), 0)) {
                    pool.threads.pop_back();
                }
            }

            // Without a thread the list holds this job alone: the caller runs it.
            if (pool.threads.empty()) {
                job = std::move(pool.jobs.back());
                pool.jobs.pop_back();
                noThread = true;
            }
        }
    }

    if (noThread) {
        job();
        return;
    }

    pool.wake.notify_one();
}

void JobThreads::Stop() {
    Pool& pool = ThePool();
    std::vector<std::unique_ptr<SThread>> threads;

    {
        std::lock_guard<std::mutex> held(pool.lock);
        pool.stopping = true;
        threads.swap(pool.threads);
    }

    pool.wake.notify_all();

    for (const std::unique_ptr<SThread>& thread : threads) {
        thread->Wait(0xFFFFFFFF);
    }
}
