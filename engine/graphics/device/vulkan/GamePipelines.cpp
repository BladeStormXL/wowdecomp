#include "engine/graphics/device/vulkan/GamePipelines.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <utility>
#include <windows.h>
#include "engine/graphics/device/CGxDevice.h"

namespace GxVk {

/// The most threads: a driver has locks of its own, and its compiler keeps memory for each of them.
static constexpr uint32_t MOST_THREADS = 8;
/// The last slot is the draws'.
static_assert(MOST_THREADS < ListMarker::SLOTS);

/**
 * Debug feature: whether an environment variable is set. WOW_VK_KEEP_LINKED has the linked pipelines drawn until the end, and
 * WOW_VK_NO_GUESSES has no part made before a draw asks for it.
 */
static bool IsAsked([[maybe_unused]] const char* variable) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    return getenv(variable) != nullptr;
#else
    return false;
#endif
}

/// The processors the client may run on: the player can leave some out.
static uint32_t Processors() {
    DWORD_PTR process = 0;
    DWORD_PTR system = 0;
    const bool known = GetProcessAffinityMask(GetCurrentProcess(), &process, &system) && process;
    return known ? static_cast<uint32_t>(std::popcount(process)) : std::thread::hardware_concurrency();
}

/**
 * While it exists, the thread runs at a lower priority than the draws, but for a thread a draw waits for. Never under the lock:
 * whoever wants that would wait for a thread that others keep from running.
 */
class GamePipelines::LowPriority {
    public:
    explicit LowPriority(const Worker* worker) : m_worker(worker) {
        if (worker) {
            SetThreadPriority(worker->handle, THREAD_PRIORITY_BELOW_NORMAL);

            // Whoever hurries it says so before it raises the priority: one of the two is seen here, or comes after.
            if (worker->hurried) {
                SetThreadPriority(worker->handle, THREAD_PRIORITY_NORMAL);
            }
        }
    }

    ~LowPriority() {
        if (this->m_worker) {
            SetThreadPriority(this->m_worker->handle, THREAD_PRIORITY_NORMAL);
        }
    }

    LowPriority(const LowPriority&) = delete;
    LowPriority& operator=(const LowPriority&) = delete;

    private:
    const Worker* m_worker;
};

/// What a part is made of, hashed. What does not change the part may still make two of them: it costs a second one.
static uint64_t PartKey(const PipelineDesc& desc, PipelinePart kind) {
    // All of the parts of a pipeline have its layout.
    std::vector<uint64_t> words = { static_cast<uint64_t>(kind), desc.records };

    switch (kind) {
        case PipelinePart::Input:
            // The inputs a program reads decide on what is read as zeros.
            words.insert(words.end(), { desc.vertex->inputs, desc.vertex->integerInputs[0], desc.vertex->integerInputs[1], static_cast<uint64_t>(desc.topology) });

            for (uint32_t i = 0; i < desc.attributeCount; i++) {
                const VertexAttribute& attribute = desc.attributes[i];
                words.push_back(static_cast<uint64_t>(attribute.format) << 32 | static_cast<uint64_t>(attribute.offset) << 16 | static_cast<uint64_t>(attribute.binding) << 8 | attribute.location);
            }

            break;
        case PipelinePart::Vertex:
            words.insert(words.end(), { desc.vertex->id, static_cast<uint64_t>(desc.polygonMode) });
            break;
        case PipelinePart::Pixel:
            words.push_back(desc.pixel->id);
            break;
        case PipelinePart::Output:
            words.insert(words.end(), { static_cast<uint64_t>(desc.colorFormat), static_cast<uint64_t>(desc.moreColors[0]), static_cast<uint64_t>(desc.moreColors[1]), static_cast<uint64_t>(desc.moreColors[2]),
                static_cast<uint64_t>(desc.depthFormat), static_cast<uint64_t>(desc.samples), desc.wholePixels, desc.blend,
                static_cast<uint64_t>(desc.source), static_cast<uint64_t>(desc.destination), desc.writeMask });
            break;
    }

    return Pipelines::Hash(words.data(), words.size() * sizeof(uint64_t));
}

GamePipelines::~GamePipelines() {
    this->Destroy();
}

void GamePipelines::Create(Pipelines& pipelines, Frames& frames, const char* listFile, FindWords findWords) {
    this->m_pipelines = &pipelines;
    this->m_frames = &frames;
    this->m_findWords = std::move(findWords);
    this->m_listFile = listFile ? listFile : "";
    this->m_restore = !this->m_listFile.empty();
    this->m_restored = !this->m_restore;
    // Few enough to leave the others to the frames and to what loads meanwhile.
    const uint32_t threads = std::clamp(Processors() / 4, 1u, MOST_THREADS);
    const std::lock_guard lock(this->m_mutex);

    for (uint32_t i = 0; i < threads; i++) {
        Worker& worker = *this->m_workers.emplace_back(std::make_unique<Worker>());
        worker.number = i;
        worker.thread = std::thread(&GamePipelines::Run, this, std::ref(worker));
    }
}

void GamePipelines::Destroy() {
    if (!this->m_pipelines) {
        return;
    }

    {
        const std::lock_guard lock(this->m_mutex);
        this->m_stop = true;
    }

    this->m_work.notify_all();
    this->m_made.notify_all();

    for (const std::unique_ptr<Worker>& worker : this->m_workers) {
        worker->thread.join();
    }

    this->m_workers.clear();
    this->m_marker.Remove();
    const Counts& counts = this->m_counts;
    CGxDevice::Log("Vulkan: pipelines of the game: %u in the file, %u made ahead; first draws: %u ready, %u in the cache, %u linked, %u waited, %.2f ms in all, the longest %.2f; %u parts made ahead, %u of them drawn",
        counts.listed, counts.known, counts.ready, counts.cached, counts.linked, counts.waited, counts.totalMs, counts.longestMs, counts.guessed, counts.guessedRight);

    // Pipelines destroys these with its own.
    for (const auto& [key, entry] : this->m_entries) {
        if (entry->stage == Stage::Made) {
            this->m_pipelines->Add(entry->desc, entry->made);
        }

        this->m_frames->Retire(entry->linked);
    }

    for (const auto& [key, part] : this->m_parts) {
        this->m_frames->Retire(part->handle);
    }

    for (const auto& [key, part] : this->m_smallParts) {
        this->m_frames->Retire(part);
    }

    if (this->m_restored && !this->m_listFile.empty()) {
        this->Save();
    }

    this->m_pipelines = nullptr;
    this->m_ready.clear();
    this->m_smallParts.clear();
    this->m_last = {};
    this->m_lastPipeline = VK_NULL_HANDLE;
    this->m_counts = {};
    this->m_entries.clear();
    this->m_parts.clear();
    this->m_knownPrograms.clear();
    this->m_wantedParts.clear();
    this->m_guesses.clear();
    this->m_knownQueue.clear();
    this->m_replacements.clear();
    this->m_done.clear();
    this->m_lacking.clear();
    this->m_lackFrames = 0;
    this->m_linkedNow.clear();
    this->m_drawsWait = false;
    this->m_backBuffer = {};
    this->m_restore = false;
    this->m_restored = false;
    this->m_marks = false;
    this->m_setAside = {};
    this->m_stop = false;
}

/// The entry of a description, made when there is none. Under the lock.
GamePipelines::Entry& GamePipelines::Find(const PipelineDesc& desc, uint64_t key) {
    std::unique_ptr<Entry>& entry = this->m_entries[key];

    if (!entry) {
        entry = std::make_unique<Entry>();
        entry->desc = desc;
        entry->key = key;
    }

    return *entry;
}

/// The same for the part of a program. Under the lock.
GamePipelines::Part& GamePipelines::FindPart(const PipelineDesc& desc, PipelinePart kind) {
    std::unique_ptr<Part>& part = this->m_parts[PartKey(desc, kind)];

    if (!part) {
        part = std::make_unique<Part>();
        part->desc = desc;
        part->kind = kind;
    }

    return *part;
}

/**
 * Makes a part or a whole pipeline without the lock, which is held again after.
 *
 * @param worker  the thread this runs on when no draw waits for it, else null
 */
template <typename T, typename F>
Pipelines::Made GamePipelines::MakeUnlocked(Lock& lock, T& made, Worker* worker, F make) {
    made.stage = Stage::Making;
    made.worker = worker;

    if (worker) {
        worker->hurried = false;
    }

    lock.unlock();
    Pipelines::Made result;

    {
        const LowPriority low(worker);
        result = make();
    }

    lock.lock();
    made.worker = nullptr;
    return result;
}

/// Waits for what a thread makes, which runs as fast as a draw from now on.
template <typename T>
void GamePipelines::WaitFor(Lock& lock, const T& made) {
    if (made.worker) {
        made.worker->hurried = true;
        SetThreadPriority(made.worker->handle, THREAD_PRIORITY_NORMAL);
    }

    this->m_made.wait(lock, [&made] { return made.stage != Stage::Making; });
}

void GamePipelines::MakePart(Lock& lock, Part& part, Worker* worker) {
    const Pipelines::Made made = this->MakeUnlocked(lock, part, worker, [&] { return this->m_pipelines->MakePart(part.desc, part.kind); });
    part.handle = Check(made.result, "vkCreateGraphicsPipelines (part)") ? made.pipeline : VK_NULL_HANDLE;
    part.stage = Stage::Made;

    // Whoever needs it next makes it.
    if (LacksMemory(made.result)) {
        part.stage = Stage::None;
        part.guessed = false;
    }

    this->m_made.notify_all();
}

/// Without memory for it, the entry is back in Stage::None, with a Lack.
void GamePipelines::MakeWhole(Lock& lock, Entry& entry, Worker* worker) {
    const bool marks = this->m_marks;
    const uint32_t slot = worker ? worker->number : MOST_THREADS;
    this->m_marked += marks;
    entry.made = this->MakeUnlocked(lock, entry, worker, [&] {
        if (marks) {
            this->m_marker.Set(slot, PipelineList::Identity(entry.desc));
        }

        const Pipelines::Made made = this->m_pipelines->Make(entry.desc);

        if (marks) {
            this->m_marker.Set(slot, 0);
        }

        return made;
    });
    this->m_marked -= marks;

    if (this->EndsMarker()) {
        this->m_work.notify_one();
    }

    entry.stage = Stage::Made;

    if (LacksMemory(entry.made.result)) {
        Check(entry.made.result, worker ? "vkCreateGraphicsPipelines (ahead)" : "vkCreateGraphicsPipelines (draw)");
        entry.stage = Stage::None;
        entry.lack = worker ? Lack::Thread : Lack::Draw;
        this->m_lacking.push_back(&entry);
    }

    this->m_made.notify_all();
}

/// Makes the whole pipeline of a draw, or waits for the thread that does. On the main thread.
void GamePipelines::MakeForDraw(Lock& lock, Entry& entry) {
    this->WaitFor(lock, entry);

    if (entry.stage < Stage::Making && entry.lack != Lack::Draw && !this->m_pipelines->Has(entry.desc)) {
        this->MakeWhole(lock, entry);
    }
}

/**
 * Gives a whole pipeline to Pipelines, if it is made. On the main thread, under the lock.
 *
 * @return null when it is not there, or was refused
 */
VkPipeline GamePipelines::Take(Entry& entry) {
    if (entry.stage == Stage::Made) {
        this->m_pipelines->Add(entry.desc, entry.made);
        entry.stage = Stage::Taken;
    } else if (entry.stage < Stage::Making && this->m_pipelines->Has(entry.desc)) {
        entry.stage = Stage::Taken;
    }

    return entry.stage == Stage::Taken ? this->m_pipelines->Get(entry.desc) : VK_NULL_HANDLE;
}

/**
 * Whether a draw has its pipeline sooner from its parts: two of them one after the other take longer than the whole one, so that one
 * is there or a thread is free for it. Under the lock.
 */
bool GamePipelines::CanLink(const PipelineDesc& desc) {
    const auto begun = [this, &desc](PipelinePart kind) { return this->FindPart(desc, kind).stage >= Stage::Making; };
    return this->m_busy < this->m_workers.size() || begun(PipelinePart::Vertex) || begun(PipelinePart::Pixel);
}

/**
 * Links the pipeline of a draw. Of two parts that are not made, one is for a thread.
 *
 * @return null when a part or the link is refused
 */
VkPipeline GamePipelines::LinkNow(Lock& lock, const PipelineDesc& desc) {
    Part& vertex = this->FindPart(desc, PipelinePart::Vertex);
    Part& pixel = this->FindPart(desc, PipelinePart::Pixel);
    const auto missing = [](const Part& part) { return part.stage < Stage::Making; };

    if (missing(vertex) && missing(pixel)) {
        pixel.stage = Stage::Queued;
        this->m_wantedParts.push_back(&pixel);
        this->m_work.notify_one();
    }

    for (Part* part : { &vertex, &pixel }) {
        // No thread began it.
        if (missing(*part)) {
            this->MakePart(lock, *part);
        }

        this->WaitFor(lock, *part);
        this->m_counts.guessedRight += part->guessed;
        part->guessed = false;
    }

    VkPipeline parts[PIPELINE_PARTS] = { VK_NULL_HANDLE, vertex.handle, pixel.handle, VK_NULL_HANDLE };

    for (const PipelinePart kind : { PipelinePart::Input, PipelinePart::Output }) {
        VkPipeline& small = this->m_smallParts[PartKey(desc, kind)];

        if (!small) {
            const Pipelines::Made made = this->m_pipelines->MakePart(desc, kind);
            small = Check(made.result, "vkCreateGraphicsPipelines (part)") ? made.pipeline : VK_NULL_HANDLE;
        }

        parts[static_cast<size_t>(kind)] = small;
    }

    if (std::ranges::find(parts, VkPipeline(VK_NULL_HANDLE)) != std::end(parts)) {
        return VK_NULL_HANDLE;
    }

    const Pipelines::Made made = this->m_pipelines->Link(desc, parts);
    return Check(made.result, "vkCreateGraphicsPipelines (link)") ? made.pipeline : VK_NULL_HANDLE;
}

/**
 * The pipeline of a description no draw had yet.
 */
VkPipeline GamePipelines::FirstDraw(const PipelineDesc& desc, uint64_t key) {
    const auto start = std::chrono::steady_clock::now();
    Lock lock(this->m_mutex);
    Entry& entry = this->Find(desc, key);
    entry.drawn = true;
    entry.unused = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;

    if (entry.stage == Stage::Made || entry.stage == Stage::Taken) {
        this->m_counts.ready++;
        return this->Take(entry);
    }

    this->m_drawsWait = true;
    // What a thread makes already is there sooner than two parts would be.
    const bool links = desc.pixel && this->m_pipelines->LinksParts() && entry.stage != Stage::Making;

    // The driver may know the whole one, and not the parts: an earlier version of the client made it.
    if (links && !IsAsked("WOW_VK_KEEP_LINKED")) {
        const Pipelines::Made made = this->m_pipelines->MakeCached(desc);

        if (made.pipeline) {
            entry.made = made;
            entry.stage = Stage::Made;
            pipeline = this->Take(entry);
            this->m_counts.cached++;
        }
    }

    if (links && !pipeline && this->CanLink(desc)) {
        entry.linked = this->LinkNow(lock, desc);
        pipeline = entry.linked;
        this->m_counts.linked += pipeline != VK_NULL_HANDLE;
        // The guesses are now worth making.
        this->m_work.notify_all();
    }

    if (entry.linked) {
        // It may have been queued, or even made, meanwhile.
        if (entry.stage == Stage::None && !IsAsked("WOW_VK_KEEP_LINKED")) {
            entry.stage = Stage::Queued;
            this->m_linkedNow.push_back(&entry);
        }
    } else if (!pipeline) {
        this->m_counts.waited++;
        this->MakeForDraw(lock, entry);
        pipeline = this->Take(entry);
    }

    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    this->m_counts.totalMs += ms;
    this->m_counts.longestMs = std::max(this->m_counts.longestMs, ms);
    return pipeline;
}

VkPipeline GamePipelines::Get(const PipelineDesc& desc) {
    if (this->m_last.vertex && desc == this->m_last) {
        return this->m_lastPipeline;
    }

    const uint64_t key = this->m_pipelines->Key(desc);
    const auto found = this->m_ready.find(key);

    if (found != this->m_ready.end()) {
        this->m_lastPipeline = found->second;
    } else {
        this->m_lastPipeline = this->FirstDraw(desc, key);
        this->m_ready.emplace(key, this->m_lastPipeline);
    }

    this->m_last = desc;
    return this->m_lastPipeline;
}

void GamePipelines::Prepare(bool pixel, FindProgram find) {
    if (!this->m_pipelines || !this->m_pipelines->LinksParts() || IsAsked("WOW_VK_NO_GUESSES")) {
        return;
    }

    const std::lock_guard lock(this->m_mutex);

    if (this->m_guesses.size() == MOST_GUESSES) {
        this->m_guesses.pop_front();
    }

    this->m_guesses.push_back({ pixel, std::move(find) });
    this->m_work.notify_one();
}

/// Keeps a pipeline of a former session for the next one, without having it made. Under the lock.
GamePipelines::Entry& GamePipelines::Know(const PipelineDesc& desc, uint32_t unused) {
    Entry& entry = this->Find(desc, this->m_pipelines->Key(desc));
    entry.unused = std::min(entry.unused, unused);
    return entry;
}

/// Has a pipeline made that no draw needs yet. Under the lock.
void GamePipelines::Queue(Entry& entry) {
    if (entry.stage == Stage::None) {
        entry.stage = Stage::Queued;
        this->m_knownQueue.push_back(&entry);
        this->m_work.notify_one();
    }
}

bool GamePipelines::Ask(const PipelineDesc& desc, bool first, std::chrono::milliseconds delay) {
    const std::lock_guard lock(this->m_mutex);
    Entry& entry = this->Find(desc, this->m_pipelines->Key(desc));

    if (entry.stage == Stage::None && entry.lack == Lack::Nobody && !this->m_pipelines->Has(desc)) {
        entry.delay = delay;
        this->Queue(entry);
    }

    if (first && entry.stage == Stage::Queued) {
        std::erase(this->m_knownQueue, &entry);
        this->m_knownQueue.push_front(&entry);
    }

    this->Take(entry);
    return entry.stage == Stage::Taken;
}

void GamePipelines::Forget(const PipelineDesc& desc) {
    const std::lock_guard lock(this->m_mutex);
    Entry& entry = this->Find(desc, this->m_pipelines->Key(desc));

    if (entry.stage == Stage::Queued && entry.unused == NEVER_USED) {
        std::erase(this->m_knownQueue, &entry);
        entry.stage = Stage::None;
        // A thread may be waiting before it makes it.
        this->m_made.notify_all();
    }
}

std::optional<VkPipeline> GamePipelines::Finish(const PipelineDesc& desc) {
    Lock lock(this->m_mutex);
    Entry& entry = this->Find(desc, this->m_pipelines->Key(desc));
    entry.drawn = true;
    entry.unused = 0;

    this->MakeForDraw(lock, entry);
    const VkPipeline pipeline = this->Take(entry);
    return entry.stage == Stage::Taken ? std::optional(pipeline) : std::nullopt;
}

/// Asks for what there is for a former back buffer again, for this one. Under the lock.
void GamePipelines::AskForBackBuffer(const TargetFormats& former) {
    // A draw that needs one of the former back buffer makes it itself.
    std::erase_if(this->m_knownQueue, [this, &former](Entry* entry) {
        const bool leaves = entry->desc.Targets() == former && entry->stage == Stage::Queued;

        // One that is drawn meanwhile keeps its turn, after the others.
        if (leaves && entry->linked) {
            this->m_replacements.push_back(entry);
        } else if (leaves) {
            entry->stage = Stage::None;
        }

        return leaves;
    });
    std::vector<const Entry*> entries;

    for (const auto& [key, entry] : this->m_entries) {
        if (entry->desc.Targets() == former) {
            entries.push_back(entry.get());
        }
    }

    std::ranges::stable_sort(entries, {}, &Entry::unused);

    for (const Entry* entry : entries) {
        PipelineDesc desc = entry->desc;
        desc.SetTargets(this->m_backBuffer);

        if (this->m_pipelines->CanMake(desc)) {
            this->Queue(this->Know(desc, entry->unused));
        }
    }
}

/**
 * Has the draws and the threads ask again, now and then, for what the driver had no memory for. Under the lock.
 *
 * @return whether a draw was left without a pipeline
 */
bool GamePipelines::TryLackingAgain() {
    if (this->m_lacking.empty() || ++this->m_lackFrames < LACK_FRAMES) {
        return false;
    }

    bool leftOut = false;

    for (Entry* entry : this->m_lacking) {
        entry->lack = Lack::Nobody;
        const auto found = this->m_ready.find(entry->key);

        if (found != this->m_ready.end() && !found->second) {
            this->m_ready.erase(found);
            leftOut = true;
        }
    }

    this->m_lacking.clear();
    this->m_lackFrames = 0;
    return leftOut;
}

bool GamePipelines::Update(const TargetFormats& backBuffer) {
    if (!this->m_pipelines) {
        return false;
    }

    const std::lock_guard lock(this->m_mutex);

    if (this->m_backBuffer != backBuffer) {
        const TargetFormats former = std::exchange(this->m_backBuffer, backBuffer);

        if (former != TargetFormats() && this->m_restored) {
            this->AskForBackBuffer(former);
        }

        this->m_work.notify_all();
    }

    if (this->m_drawsWait) {
        this->m_drawsWait = false;
        this->m_replacements.insert(this->m_replacements.end(), this->m_linkedNow.begin(), this->m_linkedNow.end());
        this->m_linkedNow.clear();
        this->m_work.notify_all();
    }

    bool changed = this->TryLackingAgain();

    for (Entry* entry : this->m_done) {
        const VkPipeline whole = this->Take(*entry);

        // One that is refused leaves the linked one.
        if (entry->linked && whole) {
            this->m_ready[entry->key] = whole;
            this->m_frames->Retire(std::exchange(entry->linked, VK_NULL_HANDLE));
            changed = true;
        }
    }

    this->m_done.clear();

    if (changed) {
        this->m_last = {};
    }

    return changed;
}

bool GamePipelines::Idle() {
    const std::lock_guard lock(this->m_mutex);
    return !this->m_busy && !this->m_drawsWait && !this->HasWork();
}

/**
 * Opens the marker, and takes out of the list, and of its file, what a session that did not end was making.
 *
 * @return whether there was such a session
 */
bool GamePipelines::ForgetLeft(PipelineList& list, const TargetFormats& backBuffer) {
    const std::optional<std::vector<uint64_t>> left = this->m_marker.Open(MarkerOf(this->m_listFile));

    if (!left) {
        return false;
    }

    const size_t before = list.pipelines.size();
    std::erase_if(list.pipelines, [&](ListedPipeline pipeline) {
        const auto isLeft = [&] { return std::ranges::find(*left, list.Identity(pipeline)) != left->end(); };
        const bool ofBackBuffer = pipeline.desc.Targets() == list.backBuffer;

        if (isLeft()) {
            return true;
        }

        // It may have been made for the back buffer of that session.
        pipeline.desc.SetTargets(backBuffer);
        return ofBackBuffer && isLeft();
    });
    const size_t forgotten = before - list.pipelines.size();
    CGxDevice::Log("Vulkan: a former session did not end while it made the pipelines of %s: this one makes none ahead, and %zu of them are forgotten", this->m_listFile.c_str(), forgotten);

    if (forgotten) {
        list.Write(this->m_listFile);
    }

    return true;
}

/**
 * Finds the programs of the pipelines of the file, and has these made. Without the lock but for the last step.
 */
void GamePipelines::Restore(Lock& lock) {
    const TargetFormats backBuffer = this->m_backBuffer;
    lock.unlock();
    PipelineList list;
    list.Read(this->m_listFile);
    const uint32_t count = static_cast<uint32_t>(list.pipelines.size());
    std::vector<const Program*> programs;
    std::vector<bool> isFound;

    // Not even its programs, then: what crashes the driver may be one of them.
    if (this->ForgetLeft(list, backBuffer)) {
        this->m_setAside = std::exchange(list, {});
    }

    for (const ListedProgram& listed : list.programs) {
        if (this->m_stop) {
            break;
        }

        const std::vector<uint32_t> words = this->m_findWords(listed.words);
        isFound.push_back(!words.empty());
        programs.push_back(words.empty() ? nullptr
            : this->m_pipelines->GetProgram(words.data(), words.size() * sizeof(uint32_t), listed.entry.c_str(), listed.constants.data(), static_cast<uint32_t>(listed.constants.size())));
    }

    // The session ends: the file stays as it is.
    if (this->m_stop) {
        lock.lock();
        return;
    }

    struct Known {
        PipelineDesc desc;
        uint32_t unused;
        bool makes;
    };

    std::vector<Known> known;

    for (const ListedPipeline& pipeline : list.pipelines) {
        // The next session may find them.
        if (!isFound[pipeline.vertex] || !isFound[pipeline.pixel]) {
            this->m_setAside.pipelines.push_back(pipeline);
            continue;
        }

        PipelineDesc desc = pipeline.desc;
        desc.vertex = programs[pipeline.vertex];
        desc.pixel = programs[pipeline.pixel];
        const bool isFormer = desc.Targets() == list.backBuffer && list.backBuffer != backBuffer;

        if (!desc.vertex || !desc.pixel || !this->m_pipelines->CanMake(desc)) {
            continue;
        }

        // Another number of samples is that of a former back buffer, or of a texture the last session drew to.
        known.push_back({ desc, pipeline.unused + 1, !isFormer && (desc.samples == backBuffer.samples || !pipeline.unused) });
        desc.SetTargets(backBuffer);

        if (isFormer && this->m_pipelines->CanMake(desc)) {
            known.push_back({ desc, pipeline.unused + 1, true });
        }
    }

    if (!this->m_setAside.pipelines.empty() && !list.pipelines.empty()) {
        this->m_setAside.programs = list.programs;
        this->m_setAside.backBuffer = list.backBuffer;
    }

    lock.lock();
    this->m_marks = true;
    this->m_counts.listed = count;

    for (const Known& one : known) {
        if (one.makes) {
            this->Queue(this->Know(one.desc, one.unused));
            this->m_counts.known++;
            this->m_knownPrograms.insert(one.desc.vertex);
            this->m_knownPrograms.insert(one.desc.pixel);
        } else {
            this->Know(one.desc, one.unused);
        }
    }

    this->m_restored = true;

    // The samples were changed meanwhile.
    if (this->m_backBuffer != backBuffer) {
        this->AskForBackBuffer(backBuffer);
    }

    this->m_work.notify_all();
}

void GamePipelines::Save() {
    PipelineList list;
    list.backBuffer = this->m_backBuffer;
    ankerl::unordered_dense::map<const Program*, uint32_t> numbers;
    const auto number = [&](const Program* program) {
        const auto [found, isNew] = numbers.try_emplace(program, static_cast<uint32_t>(list.programs.size()));

        if (isNew) {
            list.programs.push_back({ program->words, program->entry, program->constants });
        }

        return found->second;
    };

    for (const auto& [key, entry] : this->m_entries) {
        if (entry->desc.pixel) {
            ListedPipeline pipeline;
            pipeline.unused = entry->drawn ? 0 : entry->unused;
            pipeline.desc = entry->desc;
            pipeline.vertex = number(entry->desc.vertex);
            pipeline.pixel = number(entry->desc.pixel);
            list.pipelines.push_back(pipeline);
        }
    }

    // What this session left alone stays, but for what it drew.
    ankerl::unordered_dense::set<uint64_t> written;

    for (const ListedPipeline& pipeline : list.pipelines) {
        written.insert(list.Identity(pipeline));
    }

    const uint32_t first = static_cast<uint32_t>(list.programs.size());
    list.programs.insert(list.programs.end(), this->m_setAside.programs.begin(), this->m_setAside.programs.end());

    for (ListedPipeline pipeline : this->m_setAside.pipelines) {
        // The next session takes those of the last back buffer for its own.
        if (pipeline.desc.Targets() == this->m_setAside.backBuffer) {
            pipeline.desc.SetTargets(this->m_backBuffer);
        }

        if (written.insert(this->m_setAside.Identity(pipeline)).second) {
            pipeline.vertex += first;
            pipeline.pixel += first;
            pipeline.unused++;
            list.pipelines.push_back(pipeline);
        }
    }

    if (!list.Write(this->m_listFile)) {
        CGxDevice::Log("Vulkan: the list of pipelines %s could not be written", this->m_listFile.c_str());
    }
}

/// Finds a program a draw may need, and makes its part.
void GamePipelines::MakeGuess(Lock& lock, Worker& worker) {
    // What was loaded last is drawn first.
    const Guess guess = std::move(this->m_guesses.back());
    this->m_guesses.pop_back();
    lock.unlock();
    PipelineDesc desc;
    (guess.pixel ? desc.pixel : desc.vertex) = guess.find();
    lock.lock();
    const Program* program = guess.pixel ? desc.pixel : desc.vertex;

    if (!program || this->m_knownPrograms.contains(program)) {
        return;
    }

    Part& part = this->FindPart(desc, guess.pixel ? PipelinePart::Pixel : PipelinePart::Vertex);

    if (part.stage == Stage::None) {
        part.guessed = true;
        this->m_counts.guessed++;
        this->MakePart(lock, part, &worker);
    }
}

/**
 * Whether a guess is worth making: not when the draws find all they need, known from the file or by the driver, which would then
 * be busy with the guesses. It waits for the known programs, among which it may be. Under the lock.
 */
bool GamePipelines::Guesses() const {
    return this->m_restored && this->m_counts.linked && !this->m_guesses.empty();
}

/// Whether a thread that is free stays so: when first draws come, more do, and one that finds no thread waits longer. Under the lock.
bool GamePipelines::IsForDraws() const {
    return this->m_drawsWait && this->m_busy + 1 >= this->m_workers.size();
}

/// Whether a thread may take a known pipeline. A single thread always may: the draws would soon wait for these. Under the lock.
bool GamePipelines::TakesKnown() const {
    return !this->m_knownQueue.empty() && (this->m_workers.size() == 1 || !this->IsForDraws());
}

/// Whether the marker has to go: all that is known is made. Under the lock.
bool GamePipelines::EndsMarker() const {
    return this->m_marks && this->m_knownQueue.empty() && !this->m_marked;
}

/// Under the lock.
bool GamePipelines::HasWork() const {
    const bool restores = this->m_restore && this->m_backBuffer != TargetFormats();
    return restores || !this->m_wantedParts.empty() || this->TakesKnown() || this->EndsMarker() || (!this->IsForDraws() && (!this->m_replacements.empty() || this->Guesses()));
}

void GamePipelines::Run(Worker& worker) {
    worker.handle = OpenThread(THREAD_SET_INFORMATION, FALSE, GetCurrentThreadId());
    Lock lock(this->m_mutex);

    while (true) {
        this->m_work.wait(lock, [this] { return this->m_stop || this->HasWork(); });

        if (this->m_stop) {
            break;
        }

        this->m_busy++;

        if (!this->m_wantedParts.empty()) {
            Part& part = *this->m_wantedParts.front();
            this->m_wantedParts.pop_front();

            // The draw may have taken it back. It waits: this one runs as fast.
            if (part.stage == Stage::Queued) {
                this->MakePart(lock, part);
            }
        } else if (this->m_restore && this->m_backBuffer != TargetFormats()) {
            this->m_restore = false;
            this->Restore(lock);
        } else if (this->EndsMarker()) {
            this->m_marks = false;
            lock.unlock();
            this->m_marker.Remove();
            lock.lock();
        } else if (this->m_knownQueue.empty() && this->m_replacements.empty()) {
            this->MakeGuess(lock, worker);
        } else {
            std::deque<Entry*>& queue = this->m_knownQueue.empty() ? this->m_replacements : this->m_knownQueue;
            Entry& entry = *queue.front();
            queue.pop_front();

            if (entry.delay.count()) {
                this->m_made.wait_for(lock, entry.delay, [&] { return this->m_stop || entry.stage != Stage::Queued; });
            }

            if (entry.stage == Stage::Queued && !this->m_stop) {
                this->MakeWhole(lock, entry, &worker);

                if (entry.stage == Stage::Made) {
                    this->m_done.push_back(&entry);
                }
            }
        }

        this->m_busy--;
    }

    lock.unlock();
    CloseHandle(worker.handle);
}

} // namespace GxVk
