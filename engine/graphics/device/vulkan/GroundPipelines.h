#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include "engine/graphics/device/vulkan/Pipelines.h"

namespace GxVk {

/**
 * The pipelines of the ground, or of the newer buildings, made by a thread of their own: some of the newer programs take the driver tens
 * of milliseconds. The thread starts with the first one. Get is where all of them are asked for.
 */
class GroundPipelines {
    public:
    ~GroundPipelines();

    void Create(Pipelines& pipelines);
    /// Ends the thread, after the pipeline it is at.
    void Destroy();

    /**
     * On the main thread. It never waits.
     *
     * @param refused  set when the driver refused it, for who has another one to draw with: the log says nothing of it then
     * @param ahead    nothing is drawn with it yet: it is made once nothing else is left to make, or as soon as it is asked for without
     * @return null while the pipeline is not ready: it is asked for, again now and then when the driver had no memory for it; and
     *         always when the driver refused it
     */
    VkPipeline Get(const PipelineDesc& desc, bool* refused = nullptr, bool ahead = false);
    /// @param options  always the same for a program
    /// @param refused  set when there will be none, as for Get; the log says so all the same
    VkPipeline GetCompute(const Program* program, const ComputeOptions& options = {}, bool* refused = nullptr);
    /**
     * The program of a SPIR-V module of others, entry point "main", made by the same thread: these are large, and the driver takes
     * milliseconds to read one. On the main thread. It never waits.
     *
     * @param spirv  the words stay where they are as long as this object lives: the same place is the same program
     * @return nothing while it is on its way; null when the device lacks what the module needs, or its driver refuses it
     */
    std::optional<const Program*> GetProgram(std::span<const uint32_t> spirv);

    /// Programs and pipelines asked for that are not there yet.
    uint32_t Waiting() const;

    private:
    struct Entry {
        /// Without programs for a compute pipeline.
        PipelineDesc desc;
        const Program* compute = nullptr;
        ComputeOptions options;
        /// Not empty for a program alone, which is `program` once it is made.
        std::span<const uint32_t> spirv;
        const Program* program = nullptr;
        /// Whoever asked first has another one to draw with.
        bool canBeRefused = false;
        /// Of the main thread alone.
        bool refused = false;
        /// Of the main thread alone.
        bool ready = false;
        /// Of the main thread alone: it was asked for ahead, and not without since.
        bool ahead = false;
        VkPipeline pipeline = VK_NULL_HANDLE;
        /// With m_mutex held, until it is made.
        bool made = false;
        Pipelines::Made result;
        /// The calls since the driver had no memory for it.
        uint32_t lacked = 0;
    };

    /// The calls of Get or GetCompute until one the driver had no memory for is made again.
    static constexpr uint32_t LACK_CALLS = 60;

    VkPipeline Take(Entry& entry);
    void Ask(Entry& entry);
    /// Puts one that was asked for ahead before the others of its kind.
    void Hurry(Entry& entry);
    void Run();

    Pipelines* m_pipelines = nullptr;
    /// It only grows, at its end: an entry stays where it is.
    std::deque<Entry> m_entries;
    mutable std::mutex m_mutex;
    std::condition_variable m_work;
    std::deque<Entry*> m_queue;
    /// Those asked for ahead: they are made once m_queue is empty.
    std::deque<Entry*> m_later;
    bool m_stop = false;
    std::thread m_thread;
};

} // namespace GxVk
