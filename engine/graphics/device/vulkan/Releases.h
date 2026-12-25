#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
#include "engine/graphics/device/vulkan/Context.h"

namespace GxVk {

/**
 * Destroys what the GPU is done with on a thread of its own, in the order it was given.
 *
 * The end of an object may give a whole piece of memory back to the driver, and vkFreeMemory takes up to 20 ms for one.
 */
class Releases {
    public:
    explicit Releases(Context& context);
    /// Returns once everything given is destroyed.
    ~Releases();

    void Add(const Buffer& buffer);
    void Add(const Image& image);
    void Add(VkImageView view);
    void Add(VkBufferView view);
    void Add(VkPipeline pipeline);
    /// Something else to do in its turn, on the thread.
    void Add(std::function<void()> work);
    /**
     * Waits until everything given so far is destroyed.
     *
     * @return whether there was anything left to destroy
     */
    bool Finish();

    private:
    void Run();

    Context& m_context;
    std::mutex m_mutex;
    /// Work was added, or the thread is to end.
    std::condition_variable m_added;
    std::condition_variable m_finished;
    std::vector<std::function<void()>> m_work;
    /// The thread is at work on what it took from the list.
    bool m_busy = false;
    bool m_stop = false;
    std::thread m_thread;
};

} // namespace GxVk
