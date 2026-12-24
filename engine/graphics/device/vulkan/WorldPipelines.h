#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/vulkan/Pipelines.h"

namespace GxVk {

/**
 * What the targets of a draw are to its pipeline.
 */
struct TargetFormats {
    VkFormat color = VK_FORMAT_UNDEFINED;
    VkFormat depth = VK_FORMAT_UNDEFINED;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;

    bool operator==(const TargetFormats&) const = default;
};

/**
 * The pipelines of our world programs, one for each formula, vertex format, blend and kind of target, with and without shadows;
 * what is culled and the depth test are dynamic.
 *
 * Those that are asked for ahead are made for the back buffer by threads of their own, which start with the first one: a
 * driver takes from one to hundreds of milliseconds for each. A draw that waits makes its own.
 */
class WorldPipelines {
    public:
    ~WorldPipelines();

    void Create(Pipelines& pipelines);
    /**
     * Ends the threads. What was asked for or drawn is asked for again with the next device.
     */
    void Destroy();

    /**
     * From any thread, with or without a device.
     *
     * @param standsIn  one of those FinishStandIns waits for
     * @return true when nothing is left to wait for: it is ready, or the driver refused it
     */
    bool Prepare(const WorldPipeline& pipeline, bool standsIn = false);

    /**
     * On the main thread, once a frame or more: hands what was asked for to the threads, and takes what they made.
     *
     * @param backBuffer  what is made ahead is made for it; when it changes, all of it is made again, and what was not yet made
     *                    for the former one is forgotten
     */
    void Update(const TargetFormats& backBuffer);
    /**
     * Waits for those that stand in for others, for the last back buffer. On the main thread.
     */
    void FinishStandIns();

    /**
     * The pipeline of a draw, on the main thread, waited for if it must; null when the driver refuses it.
     */
    VkPipeline Get(const WorldPipeline& pipeline, const TargetFormats& targets);
    /**
     * The same without a wait: one that is not ready is asked for, before those no draw needs yet.
     *
     * @return nothing while it is not ready
     */
    std::optional<VkPipeline> TryGet(const WorldPipeline& pipeline, const TargetFormats& targets);

    private:
    enum class Stage {
        /// The main thread has to find its programs.
        Asked,
        /// Waits for a thread.
        Queued,
        /// A thread or a draw makes it.
        Making,
        /// Pipelines does not have it yet.
        Made,
        Ready,
    };

    struct Entry {
        Stage stage = Stage::Asked;
        /// A draw needs it.
        bool wanted = false;
        uint32_t formula = 0;
        PipelineDesc desc;
        Pipelines::Made made;
        /// Null in Ready: it was refused.
        VkPipeline pipeline = VK_NULL_HANDLE;
    };

    static constexpr uint32_t NO_TARGETS = UINT32_MAX;

    /// There are programs for it.
    static bool Exists(const WorldPipeline& pipeline);
    static uint64_t Key(const WorldPipeline& pipeline, uint32_t targets);
    static WorldPipeline Pipeline(uint64_t key);
    uint32_t FindTargets(const TargetFormats& targets);
    Entry& Find(uint64_t key);
    void Describe(Entry& entry, uint64_t key);
    void Take(Entry& entry);
    void Know(uint64_t known);
    void Forget();
    void Run();

    Pipelines* m_pipelines = nullptr;

    // Of the main thread.
    std::vector<TargetFormats> m_targets;
    ankerl::unordered_dense::map<uint64_t, VkPipeline> m_ready;
    TargetFormats m_lastTargets;
    uint32_t m_lastTargetsNumber = NO_TARGETS;

    /// Over what follows.
    std::mutex m_mutex;
    std::condition_variable m_work;
    std::condition_variable m_made;
    ankerl::unordered_dense::map<uint64_t, std::unique_ptr<Entry>> m_entries;
    /// The targets of what is made ahead.
    uint32_t m_backBuffer = NO_TARGETS;
    std::vector<uint64_t> m_asked;
    std::deque<Entry*> m_queue;
    std::vector<Entry*> m_done;
    /// All that was asked for or drawn, without its targets.
    std::vector<uint64_t> m_known;
    /// Those of them that stand in for others.
    std::vector<uint64_t> m_standIns;
    bool m_stop = false;
    std::vector<std::thread> m_threads;
    /// How many of them make a pipeline.
    size_t m_busy = 0;
};

} // namespace GxVk
