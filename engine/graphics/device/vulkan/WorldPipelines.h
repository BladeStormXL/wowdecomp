#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/vulkan/GamePipelines.h"

namespace GxVk {

/**
 * The pipelines of our world programs, one for each formula, vertex format, blend and kind of target, with and without shadows;
 * what is culled and the depth test are dynamic.
 *
 * Those that are asked for ahead are made for the back buffer by the threads of GamePipelines, which also know those of former
 * sessions: a driver takes from one to hundreds of milliseconds for each. A draw that waits makes its own.
 */
class WorldPipelines {
    public:
    ~WorldPipelines();

    /// @param makers  it outlives this, or its Destroy
    void Create(Pipelines& pipelines, GamePipelines& makers);
    /**
     * What was asked for or drawn is asked for again with the next device.
     */
    void Destroy();
    /**
     * One of the modules of our world programs, by its hash (GamePipelines::FindWords).
     */
    static std::vector<uint32_t> FindWords(uint64_t hash);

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
        /// The threads were asked for it.
        Queued,
        Ready,
    };

    struct Entry {
        Stage stage = Stage::Asked;
        /// A draw needs it.
        bool wanted = false;
        uint32_t formula = 0;
        PipelineDesc desc;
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
    bool Ask(Entry& entry, bool first);
    void Know(uint64_t known);
    void Forget();

    Pipelines* m_pipelines = nullptr;
    GamePipelines* m_makers = nullptr;

    // Of the main thread.
    std::vector<TargetFormats> m_targets;
    ankerl::unordered_dense::map<uint64_t, VkPipeline> m_ready;
    TargetFormats m_lastTargets;
    uint32_t m_lastTargetsNumber = NO_TARGETS;

    /// Over what follows.
    std::mutex m_mutex;
    ankerl::unordered_dense::map<uint64_t, std::unique_ptr<Entry>> m_entries;
    /// The targets of what is made ahead.
    uint32_t m_backBuffer = NO_TARGETS;
    std::vector<uint64_t> m_asked;
    std::vector<Entry*> m_queued;
    /// All that was asked for or drawn, without its targets.
    std::vector<uint64_t> m_known;
    /// Those of them that stand in for others.
    std::vector<uint64_t> m_standIns;
};

} // namespace GxVk
