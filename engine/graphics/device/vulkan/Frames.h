#pragma once

#include <deque>
#include <memory>
#include <vector>
#include "engine/graphics/device/vulkan/Context.h"
#include "engine/graphics/device/vulkan/Releases.h"

namespace GxVk {

/**
 * Mapped memory of the submission being recorded, valid until the GPU has run it.
 */
struct Slice {
    uint8_t* data = nullptr;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceAddress address = 0;
};

/**
 * Records and submits the GPU's work, numbers each submission on one timeline semaphore, and keeps what a submission
 * uses alive until the GPU has run it.
 *
 * A submission is two command buffers: the uploads, then the draws. A texture filled in the uploads is ready for every
 * draw of the submission, without a break in the render pass under way.
 */
class Frames {
    public:
    bool Create(Context& context);
    /**
     * Waits for the GPU, then destroys everything, retired objects included.
     */
    void Destroy();

    /// The draws' command buffer, opened when needed.
    VkCommandBuffer Commands();
    /// The uploads' command buffer: runs before every command of Commands().
    VkCommandBuffer Uploads();

    /// The number of the submission being recorded.
    uint64_t Current() const { return this->m_current; }
    bool Done(uint64_t submission);
    /// Whether the last question already said so: the driver is not asked, which takes longer than most draws.
    bool KnownDone(uint64_t submission) const { return submission <= this->m_completed; }
    /// Waits for a submission; the one being recorded is submitted first (no rendering may be open).
    void Wait(uint64_t submission);

    /**
     * Takes @p size bytes of mapped memory, for data the current submission reads once.
     */
    Slice Upload(VkDeviceSize size, VkDeviceSize alignment);

    /// Destroys an object once the current submission has run, without a wait for the driver: see Releases.
    void Retire(Buffer& buffer);
    void Retire(Image& image);
    void Retire(VkImageView view);
    void Retire(VkBufferView view);
    void Retire(VkPipeline pipeline);
    /// The same for a buffer the GPU is done with already.
    void Release(Buffer& buffer);

    /**
     * Submits what is recorded. At most FRAMES_IN_FLIGHT submissions wait: it blocks until the oldest one has run.
     *
     * @param wait    a binary semaphore the copies and blits of the draws' command buffer wait for, or null
     * @param signal  a binary semaphore signalled at the end, or null
     * @return the submission's number
     */
    uint64_t Submit(VkSemaphore wait = VK_NULL_HANDLE, VkSemaphore signal = VK_NULL_HANDLE);
    /**
     * Submits what is recorded and waits for the GPU to have run it.
     */
    void Finish();

    /**
     * The device is lost, or it refused a submission, and what that one held with it: nothing is submitted any more,
     * every submission counts as done, and the device has to be made again.
     */
    bool Lost() const { return this->m_lost; }

    /// Video memory is short: fewer upload blocks wait for the next peak.
    void SetShort(bool isShort) { this->m_isShort = isShort; }
    bool IsShort() const { return this->m_isShort; }

    /// Called at the start of each draws' command buffer (the bindless set and other state that has to be bound again).
    void (*m_onBegin)(VkCommandBuffer commands, void* param) = nullptr;
    void* m_onBeginParam = nullptr;

    private:
    struct Retired {
        uint64_t submission = 0;
        Buffer buffer;
        Image image;
        VkImageView view = VK_NULL_HANDLE;
        VkBufferView bufferView = VK_NULL_HANDLE;
        VkPipeline pipeline = VK_NULL_HANDLE;
    };

    struct Slot {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer uploads = VK_NULL_HANDLE;
        VkCommandBuffer draws = VK_NULL_HANDLE;
        bool uploadsOpen = false;
        bool drawsOpen = false;
        uint64_t submission = 0;
        /// The upload blocks this slot fills, the first m_block of them used.
        std::vector<Buffer> blocks;
        size_t block = 0;
        VkDeviceSize blockOffset = 0;
        /// For how many of its submissions in a row it had more of them than it keeps.
        uint32_t spared = 0;
#ifdef WOWDECOMP_DEBUG_FEATURES
        /// Timestamps: the start of the uploads, the start of the draws, their end.
        VkQueryPool times = VK_NULL_HANDLE;
        bool uploadsTimed = false;
        bool drawsTimed = false;
#endif
    };

    void Collect();
    /// Goes on after a call that waits or submits failed: see Lost.
    void Lose(VkResult result);
#ifdef WOWDECOMP_DEBUG_FEATURES
    void CreateTimes(Slot& slot);
    /// Counts the GPU time of a submission that has run (GxPerf_GpuMicroseconds).
    void ReadTimes(Slot& slot);
#endif

    Context* m_context = nullptr;
    VkSemaphore m_timeline = VK_NULL_HANDLE;
    uint64_t m_current = 1;
    uint64_t m_completed = 0;
    Slot m_slots[FRAMES_IN_FLIGHT];
    uint32_t m_slot = 0;
    std::deque<Retired> m_retired;
    std::unique_ptr<Releases> m_releases;
    bool m_lost = false;
    bool m_isShort = false;
#ifdef WOWDECOMP_DEBUG_FEATURES
    /// When the GPU ended the last submission counted: the next one is counted from there at the earliest.
    uint64_t m_timesEnd = 0;
#endif
};

/**
 * Records the barrier that takes an image to a layout and a use, and remembers them; nothing when the image is already
 * there, neither use writes, and an earlier barrier covers these stages and accesses. Never while rendering is open, unless
 * the image is known to be there.
 */
void Transition(VkCommandBuffer commands, Image& image, VkImageLayout layout, VkPipelineStageFlags2 stages, VkAccessFlags2 access);

} // namespace GxVk
