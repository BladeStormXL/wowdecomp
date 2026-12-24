#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/vulkan/PipelineList.h"

namespace GxVk {

/**
 * The pipelines of the game's own programs, made ahead of their first draw by threads: a driver takes from one to tens of
 * milliseconds for each, and a draw cannot be left out.
 *
 * Those that former sessions drew are in a file (PipelineList) and are made from the start. A new one is linked from its parts when
 * the GPU can do that (Features::pipelineParts) and the driver's cache does not have it whole: the parts of a vertex and a pixel program are made when the game is likely to
 * draw with them, and the whole pipeline, which the GPU may run faster, replaces the linked one later. On another GPU the
 * draw waits for the whole one.
 */
class GamePipelines {
    public:
    /// The SPIR-V with a hash (Pipelines::Hash), empty when there is none. From any thread, until Destroy.
    using FindWords = std::function<std::span<const uint32_t>(uint64_t hash)>;
    /// Gives a program, or null. On a thread.
    using FindProgram = std::function<const Program*()>;

    /// What was made since the start.
    struct Counts {
        /// Pipelines of the file, and what the threads were asked to make of them: those whose program is gone are missing, and those
        /// of another back buffer are there twice.
        uint32_t listed = 0;
        uint32_t known = 0;
        /// First draws that found their pipeline ready, that took it from the driver's cache, that linked it, and that waited for all
        /// of it.
        uint32_t ready = 0;
        uint32_t cached = 0;
        uint32_t linked = 0;
        uint32_t waited = 0;
        /// Programs whose part was made before a draw asked, and those of them that a draw then linked.
        uint32_t guessed = 0;
        uint32_t guessedRight = 0;
        /// The time of the first draws that did not find it ready, and the longest of them.
        double totalMs = 0.0;
        double longestMs = 0.0;
    };

    ~GamePipelines();

    /**
     * Starts the threads.
     *
     * @param listFile  the pipelines of former sessions; null for none
     */
    void Create(Pipelines& pipelines, Frames& frames, const char* listFile, FindWords findWords);
    /**
     * Ends the threads, writes the file and destroys what Pipelines does not own. The GPU has finished.
     */
    void Destroy();

    /**
     * The pipeline of a draw, on the main thread, good until the next Update; null when the driver refuses it.
     *
     * Asking again for the last one is one comparison.
     */
    VkPipeline Get(const PipelineDesc& desc);
    /**
     * Has the part of a program made, on the main thread: a draw may need it soon. Only once a draw had to link its pipeline.
     */
    void Prepare(bool pixel, FindProgram find);
    /**
     * Between two frames, on the main thread: takes what the threads made. When the back buffer changes, what was made for
     * the former one is made for the new one too.
     *
     * @return whether a pipeline Get gave before is another one now
     */
    bool Update(const TargetFormats& backBuffer);

    const Counts& GetCounts() const { return this->m_counts; }
    /// Whether the threads have nothing left to do.
    bool Idle();

    private:
    enum class Stage {
        /// Nobody was asked for it.
        None,
        /// Waits for a thread.
        Queued,
        /// A thread or a draw makes it.
        Making,
        Made,
        /// A pipeline that Pipelines has.
        Taken,
    };

    struct Part {
        Stage stage = Stage::None;
        PipelineDesc desc;
        PipelinePart kind = PipelinePart::Vertex;
        bool guessed = false;
        /// Null when it was refused.
        VkPipeline handle = VK_NULL_HANDLE;
    };

    struct Entry {
        Stage stage = Stage::None;
        PipelineDesc desc;
        uint64_t key = 0;
        Pipelines::Made made;
        /// What stands for it until it is made.
        VkPipeline linked = VK_NULL_HANDLE;
        /// The sessions that ended since a draw used it; 0 for this one.
        uint32_t unused = 0;
        bool drawn = false;
    };

    struct Guess {
        bool pixel;
        FindProgram find;
    };

    using Lock = std::unique_lock<std::mutex>;

    Entry& Find(const PipelineDesc& desc, uint64_t key);
    Part& FindPart(const PipelineDesc& desc, PipelinePart kind);
    VkPipeline FirstDraw(const PipelineDesc& desc, uint64_t key);
    VkPipeline LinkNow(Lock& lock, const PipelineDesc& desc);
    VkPipeline Take(Entry& entry);
    void MakePart(Lock& lock, Part& part);
    void MakeWhole(Lock& lock, Entry& entry);
    void MakeGuess(Lock& lock);
    void Ask(const PipelineDesc& desc, uint32_t unused);
    void AskForBackBuffer(const TargetFormats& former);
    bool Guesses() const;
    bool HasWork() const;
    void Restore(Lock& lock);
    void Save();
    void Run();

    Pipelines* m_pipelines = nullptr;
    Frames* m_frames = nullptr;
    FindWords m_findWords;
    std::string m_listFile;

    // Of the main thread.
    ankerl::unordered_dense::map<uint64_t, VkPipeline> m_ready;
    PipelineDesc m_last;
    VkPipeline m_lastPipeline = VK_NULL_HANDLE;
    /// The parts without a program, which take no time to make.
    ankerl::unordered_dense::map<uint64_t, VkPipeline> m_smallParts;
    Counts m_counts;

    /// Over what follows.
    std::mutex m_mutex;
    std::condition_variable m_work;
    std::condition_variable m_made;
    ankerl::unordered_dense::map<uint64_t, std::unique_ptr<Entry>> m_entries;
    ankerl::unordered_dense::map<uint64_t, std::unique_ptr<Part>> m_parts;
    /// The programs of the known pipelines: their parts are of no use.
    ankerl::unordered_dense::set<const Program*> m_knownPrograms;
    /// In the order the threads take them: a part a draw waits for, the known pipelines, the guesses, then those that replace a linked
    /// one.
    std::deque<Part*> m_wantedParts;
    std::deque<Guess> m_guesses;
    std::deque<Entry*> m_knownQueue;
    std::deque<Entry*> m_replacements;
    /// Whole pipelines that Update has to take.
    std::vector<Entry*> m_done;
    TargetFormats m_backBuffer;
    /// The file is still to be read: the first thread does it once there is a back buffer.
    bool m_restore = false;
    bool m_restored = false;
    bool m_stop = false;
    uint32_t m_busy = 0;
    std::vector<std::thread> m_threads;
};

} // namespace GxVk
