#include "engine/services/JobThreads.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace {
    struct Pool {
        std::mutex lock;
        std::condition_variable wake;
        std::deque<std::function<void()>> jobs;
        std::vector<std::thread> threads;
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
}

uint32_t JobThreads::Count() {
    const uint32_t processors = std::thread::hardware_concurrency();
    return processors > 3 ? processors - 2 : 1;
}

void JobThreads::Run(std::function<void()> job) {
    Pool& pool = ThePool();

    {
        std::lock_guard<std::mutex> held(pool.lock);
        pool.jobs.push_back(std::move(job));

        if (pool.threads.empty()) {
            pool.stopping = false;
            const uint32_t count = JobThreads::Count();

            for (uint32_t i = 0; i < count; i++) {
                pool.threads.emplace_back([&pool] { pool.Work(); });
            }
        }
    }

    pool.wake.notify_one();
}

void JobThreads::Stop() {
    Pool& pool = ThePool();
    std::vector<std::thread> threads;

    {
        std::lock_guard<std::mutex> held(pool.lock);
        pool.stopping = true;
        threads.swap(pool.threads);
    }

    pool.wake.notify_all();

    for (std::thread& thread : threads) {
        thread.join();
    }
}
