#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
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
 * draw with them, and the whole pipeline, which the GPU may run faster, replaces the linked one later. On another GPU, or when no
 * thread is free to make one of the two parts, the draw waits for the whole one.
 *
 * What the driver makes ahead of the draws is made at a lower priority, until a draw waits for it.
 *
 * The pipelines of our own world programs (WorldPipelines) are asked for whole here: they share the threads and the file.
 */
class GamePipelines {
    public:
    /// The SPIR-V with a hash (Pipelines::Hash), empty when there is none. From any thread, until Destroy.
    using FindWords = std::function<std::vector<uint32_t>(uint64_t hash)>;
    /// Gives a program, or null. On a thread.
    using FindProgram = std::function<const Program*()>;

    /// The guesses that wait: the oldest ones are forgotten.
    static constexpr size_t MOST_GUESSES = 256;
    /// The frames until a pipeline the driver had no memory for is asked for again.
    static constexpr uint32_t LACK_FRAMES = 60;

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
     * The pipeline of a draw, on the main thread, good until the next Update; null when the driver refuses it, or has no memory
     * for it for now (LACK_FRAMES).
     *
     * Asking again for the last one is one comparison.
     */
    VkPipeline Get(const PipelineDesc& desc);
    /**
     * Has the whole pipeline of a description made for one that waits for it in its own way, on the main thread. It is asked again
     * until it is there.
     *
     * @param first  before those that no draw needs yet
     * @param delay  a thread waits this long before it makes it
     * @return whether Pipelines has it now, refused or not
     */
    bool Ask(const PipelineDesc& desc, bool first, std::chrono::milliseconds delay = {});
    /// Takes that back, but for what a thread began or a former session drew.
    void Forget(const PipelineDesc& desc);
    /**
     * The whole pipeline of a draw, on the main thread, waited for if it must; null when the driver refuses it.
     *
     * @return nothing while the driver has no memory for it
     */
    std::optional<VkPipeline> Finish(const PipelineDesc& desc);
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

    /// The file of a marker (ListMarker), beside that of the list.
    static std::string MarkerOf(const std::string& listFile) { return listFile + ".making"; }
    const Counts& GetCounts() const { return this->m_counts; }
    /// Whether the threads have nothing left to do, now or after the next Update.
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

    /// Who last found the driver without memory for a pipeline that is back in Stage::None.
    enum class Lack {
        Nobody,
        /// No thread is given it again, but a draw makes it itself.
        Thread,
        /// Nobody tries again.
        Draw,
    };

    /// One of the threads.
    struct Worker {
        std::thread thread;
        uint32_t number = 0;
        void* handle = nullptr;
        /// A draw waits for what it makes.
        std::atomic<bool> hurried = false;
    };

    class LowPriority;

    struct Part {
        Stage stage = Stage::None;
        /// Who makes it at a lower priority.
        Worker* worker = nullptr;
        PipelineDesc desc;
        PipelinePart kind = PipelinePart::Vertex;
        bool guessed = false;
        /// Null when it was refused.
        VkPipeline handle = VK_NULL_HANDLE;
    };

    struct Entry {
        Stage stage = Stage::None;
        /// Who makes it at a lower priority.
        Worker* worker = nullptr;
        PipelineDesc desc;
        uint64_t key = 0;
        Pipelines::Made made;
        /// What stands for it until it is made.
        VkPipeline linked = VK_NULL_HANDLE;
        /// The sessions that ended since a draw used it; none did when it was only made ahead.
        uint32_t unused = NEVER_USED;
        std::chrono::milliseconds delay = {};
        /// Until Update lets all try again.
        Lack lack = Lack::Nobody;
        bool drawn = false;
    };

    static constexpr uint32_t NEVER_USED = UINT32_MAX;

    struct Guess {
        bool pixel;
        FindProgram find;
    };

    using Lock = std::unique_lock<std::mutex>;

    Entry& Find(const PipelineDesc& desc, uint64_t key);
    Part& FindPart(const PipelineDesc& desc, PipelinePart kind);
    VkPipeline FirstDraw(const PipelineDesc& desc, uint64_t key);
    bool CanLink(const PipelineDesc& desc);
    VkPipeline LinkNow(Lock& lock, const PipelineDesc& desc);
    VkPipeline Take(Entry& entry);
    template <typename T, typename F>
    Pipelines::Made MakeUnlocked(Lock& lock, T& made, Worker* worker, F make);
    void MakePart(Lock& lock, Part& part, Worker* worker = nullptr);
    void MakeWhole(Lock& lock, Entry& entry, Worker* worker = nullptr);
    void MakeForDraw(Lock& lock, Entry& entry);
    void MakeGuess(Lock& lock, Worker& worker);
    template <typename T>
    void WaitFor(Lock& lock, const T& made);
    Entry& Know(const PipelineDesc& desc, uint32_t unused);
    void Queue(Entry& entry);
    void AskForBackBuffer(const TargetFormats& former);
    bool TryLackingAgain();
    bool Guesses() const;
    bool IsForDraws() const;
    bool TakesKnown() const;
    bool HasWork() const;
    void Restore(Lock& lock);
    bool ForgetLeft(PipelineList& list, const TargetFormats& backBuffer);
    bool EndsMarker() const;
    void Save();
    void Run(Worker& worker);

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
    /// Those that were linked in this frame: the threads replace them from the next one on, and are the draws' until then.
    std::vector<Entry*> m_linkedNow;

    /// Over what follows.
    std::mutex m_mutex;
    std::condition_variable m_work;
    std::condition_variable m_made;
    ankerl::unordered_dense::map<uint64_t, std::unique_ptr<Entry>> m_entries;
    ankerl::unordered_dense::map<uint64_t, std::unique_ptr<Part>> m_parts;
    /// The programs of the known pipelines: their parts are of no use.
    ankerl::unordered_dense::set<const Program*> m_knownPrograms;
    /// In the order the threads take them: a part a draw waits for, the known pipelines, those that replace a linked one, then the
    /// guesses, the last one first.
    std::deque<Part*> m_wantedParts;
    std::deque<Entry*> m_knownQueue;
    std::deque<Entry*> m_replacements;
    std::deque<Guess> m_guesses;
    /// Whole pipelines that Update has to take.
    std::vector<Entry*> m_done;
    /// Those with a Lack, and the frames since the last ones were tried again.
    std::vector<Entry*> m_lacking;
    uint32_t m_lackFrames = 0;
    TargetFormats m_backBuffer;
    /// The file is still to be read: the first thread does it once there is a back buffer.
    bool m_restore = false;
    bool m_restored = false;
    ListMarker m_marker;
    /// The marker is there, until all of the known queue is made.
    bool m_marks = false;
    /// How many pipelines that are being made have their place in it.
    uint32_t m_marked = 0;
    /// What this session left alone of the list: all of it when a former one did not end, else those whose programs are not found.
    PipelineList m_setAside;
    std::atomic<bool> m_stop = false;
    /// How many of the threads are at work.
    uint32_t m_busy = 0;
    /// A draw of this frame did not find its pipeline ready.
    bool m_drawsWait = false;
    std::vector<std::unique_ptr<Worker>> m_workers;
};

} // namespace GxVk
