#ifndef ENGINE_SOURCE_BASE_SIGNAL_H
#define ENGINE_SOURCE_BASE_SIGNAL_H

#include <chrono>
#include <condition_variable>
#include <mutex>

/**
 * What a thread waits for in place of sleeping and looking again: another thread raises it when there is something to
 * do. A signal raised while nobody waits stays raised, so the next wait returns at once and nothing is missed between a
 * look at the work and the wait. One wait takes it down.
 */
class Signal {
    public:
    void Raise() {
        {
            std::lock_guard lock(m_mutex);
            m_raised = true;
        }

        m_changed.notify_one();
    }

    void Wait() {
        std::unique_lock lock(m_mutex);
        m_changed.wait(lock, [this] { return m_raised; });
        m_raised = false;
    }

    /** @return false when the time ran out with the signal down */
    bool WaitFor(std::chrono::milliseconds timeout) {
        std::unique_lock lock(m_mutex);
        const bool raised = m_changed.wait_for(lock, timeout, [this] { return m_raised; });
        m_raised = false;
        return raised;
    }

    private:
    std::mutex m_mutex;
    std::condition_variable m_changed;
    bool m_raised = false;
};

#endif
