#ifndef ENGINE_AUDIO_THREAD_H
#define ENGINE_AUDIO_THREAD_H

// What the system offers to a thread that must give sound on time.

namespace audio::detail {

// For the thread that makes it, until it leaves: the system's class for sound threads where there is one, else a high
// priority; and numbers too small to matter are taken for zero, which keeps a decaying filter or reverb from costing
// many times more when it nears silence.
class MixingThreadScope {
    public:
    explicit MixingThreadScope(bool raisePriority);
    ~MixingThreadScope();
    MixingThreadScope(const MixingThreadScope&) = delete;
    MixingThreadScope& operator=(const MixingThreadScope&) = delete;

    // "sound class", "high priority" or "normal priority": for the log.
    const char* priority() const { return m_priority; }

    private:
    void* m_task = nullptr;
    int m_oldPriority = 0;
    bool m_raised = false;
    unsigned m_oldControl = 0;
    const char* m_priority = "normal priority";
};

// The priority of a device's own thread, for the stand-in device of the tests.
void raiseToDevicePriority();

}

#endif
