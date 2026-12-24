#include "engine/graphics/device/vulkan/GamePipelines.h"
#include <algorithm>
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

static TargetFormats TargetsOf(const PipelineDesc& desc) {
    return { desc.colorFormat, desc.depthFormat, desc.samples };
}

static PipelineDesc WithTargets(PipelineDesc desc, const TargetFormats& targets) {
    desc.colorFormat = targets.color;
    desc.depthFormat = targets.depth;
    desc.samples = targets.samples;
    return desc;
}

static bool Same(const PipelineDesc& a, const PipelineDesc& b) {
    return a.vertex == b.vertex && a.pixel == b.pixel && a.attributeCount == b.attributeCount && a.topology == b.topology && a.polygonMode == b.polygonMode && TargetsOf(a) == TargetsOf(b)
        && a.wholePixels == b.wholePixels && a.blend == b.blend && a.source == b.source && a.destination == b.destination && a.writeMask == b.writeMask
        && std::equal(a.attributes, a.attributes + a.attributeCount, b.attributes);
}

/// What a part is made of, hashed. What does not change the part may still make two of them: it costs a second one.
static uint64_t PartKey(const PipelineDesc& desc, PipelinePart kind) {
    std::vector<uint64_t> words = { static_cast<uint64_t>(kind) };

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
            words.insert(words.end(), { static_cast<uint64_t>(desc.colorFormat), static_cast<uint64_t>(desc.depthFormat), static_cast<uint64_t>(desc.samples), desc.wholePixels, desc.blend,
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
    const uint32_t threads = std::clamp(std::thread::hardware_concurrency() / 4, 1u, MOST_THREADS);

    for (uint32_t i = 0; i < threads; i++) {
        this->m_threads.emplace_back(&GamePipelines::Run, this);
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

    for (std::thread& thread : this->m_threads) {
        thread.join();
    }

    this->m_threads.clear();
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
    this->m_backBuffer = {};
    this->m_restore = false;
    this->m_restored = false;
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

/// Makes a part without the lock, which is held again after.
void GamePipelines::MakePart(Lock& lock, Part& part) {
    part.stage = Stage::Making;
    lock.unlock();
    const Pipelines::Made made = this->m_pipelines->MakePart(part.desc, part.kind);
    lock.lock();
    part.handle = Check(made.result, "vkCreateGraphicsPipelines (part)") ? made.pipeline : VK_NULL_HANDLE;
    part.stage = Stage::Made;
    this->m_made.notify_all();
}

/// The same for a whole pipeline.
void GamePipelines::MakeWhole(Lock& lock, Entry& entry) {
    entry.stage = Stage::Making;
    lock.unlock();
    const Pipelines::Made made = this->m_pipelines->Make(entry.desc);
    lock.lock();
    entry.made = made;
    entry.stage = Stage::Made;
    this->m_made.notify_all();
}

/// Gives a whole pipeline to Pipelines. On the main thread, under the lock.
VkPipeline GamePipelines::Take(Entry& entry) {
    if (entry.stage == Stage::Made) {
        this->m_pipelines->Add(entry.desc, entry.made);
        entry.stage = Stage::Taken;
    }

    return this->m_pipelines->Get(entry.desc);
}

/**
 * Links the pipeline of a draw. Of two parts that are not made, one is for a thread.
 *
 * @return null when a part or the link is refused
 */
VkPipeline GamePipelines::LinkNow(Lock& lock, const PipelineDesc& desc) {
    Part& vertex = this->FindPart(desc, PipelinePart::Vertex);
    Part& pixel = this->FindPart(desc, PipelinePart::Pixel);
    const auto missing = [](const Part& part) { return part.stage == Stage::None || part.stage == Stage::Queued; };

    if (missing(vertex) && missing(pixel)) {
        pixel.stage = Stage::Queued;
        this->m_wantedParts.push_back(&pixel);
        this->m_work.notify_one();
    }

    for (Part* part : { &vertex, &pixel }) {
        // No thread was free for it.
        if (missing(*part)) {
            this->MakePart(lock, *part);
        }

        this->m_made.wait(lock, [part] { return part->stage == Stage::Made; });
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

    const Pipelines::Made made = this->m_pipelines->Link(parts);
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

    if (links && !pipeline) {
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
            this->m_replacements.push_back(&entry);
            this->m_work.notify_one();
        }
    } else if (!pipeline) {
        this->m_counts.waited++;

        if (entry.stage == Stage::None || entry.stage == Stage::Queued) {
            this->MakeWhole(lock, entry);
        }

        this->m_made.wait(lock, [&entry] { return entry.stage != Stage::Making; });
        pipeline = this->Take(entry);
    }

    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    this->m_counts.totalMs += ms;
    this->m_counts.longestMs = std::max(this->m_counts.longestMs, ms);
    return pipeline;
}

VkPipeline GamePipelines::Get(const PipelineDesc& desc) {
    if (this->m_last.vertex && Same(desc, this->m_last)) {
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
    this->m_guesses.push_back({ pixel, std::move(find) });
    this->m_work.notify_one();
}

/// Has a pipeline made that no draw needs yet. Under the lock.
void GamePipelines::Ask(const PipelineDesc& desc, uint32_t unused) {
    Entry& entry = this->Find(desc, this->m_pipelines->Key(desc));

    if (entry.stage == Stage::None) {
        entry.stage = Stage::Queued;
        entry.unused = unused;
        this->m_knownQueue.push_back(&entry);
    }
}

/// Asks for what there is for a former back buffer again, for this one. Under the lock.
void GamePipelines::AskForBackBuffer(const TargetFormats& former) {
    // A draw that needs one of the former back buffer makes it itself.
    std::erase_if(this->m_knownQueue, [&former](Entry* entry) {
        const bool leaves = TargetsOf(entry->desc) == former && entry->stage == Stage::Queued;
        entry->stage = leaves ? Stage::None : entry->stage;
        return leaves;
    });
    std::vector<const Entry*> entries;

    for (const auto& [key, entry] : this->m_entries) {
        if (TargetsOf(entry->desc) == former) {
            entries.push_back(entry.get());
        }
    }

    std::ranges::stable_sort(entries, {}, &Entry::unused);

    for (const Entry* entry : entries) {
        const PipelineDesc desc = WithTargets(entry->desc, this->m_backBuffer);

        if (this->m_pipelines->CanMake(desc)) {
            this->Ask(desc, entry->unused);
        }
    }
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

    bool changed = false;

    for (Entry* entry : this->m_done) {
        if (entry->stage != Stage::Made) {
            continue;
        }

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
    return !this->m_busy && !this->HasWork();
}

/**
 * Finds the programs of the pipelines of the file, and has these made. Without the lock but for the last step.
 */
void GamePipelines::Restore(Lock& lock) {
    const TargetFormats backBuffer = this->m_backBuffer;
    lock.unlock();
    PipelineList list;
    list.Read(this->m_listFile);
    std::vector<const Program*> programs;

    for (const ListedProgram& listed : list.programs) {
        const std::vector<uint32_t> words = this->m_findWords(listed.words);
        programs.push_back(words.empty() ? nullptr
            : this->m_pipelines->GetProgram(words.data(), words.size() * sizeof(uint32_t), listed.entry.c_str(), listed.constants.data(), static_cast<uint32_t>(listed.constants.size())));
    }

    std::vector<ListedPipeline> known;

    for (ListedPipeline pipeline : list.pipelines) {
        PipelineDesc& desc = pipeline.desc;
        desc.vertex = programs[pipeline.vertex];
        desc.pixel = programs[pipeline.pixel];

        if (!desc.vertex || !desc.pixel) {
            continue;
        }

        if (TargetsOf(desc) == list.backBuffer && list.backBuffer != backBuffer) {
            known.push_back(pipeline);
            known.back().desc = WithTargets(desc, backBuffer);
        }

        known.push_back(pipeline);
    }

    std::erase_if(known, [this](const ListedPipeline& pipeline) { return !this->m_pipelines->CanMake(pipeline.desc); });
    lock.lock();
    this->m_counts.listed = static_cast<uint32_t>(list.pipelines.size());
    this->m_counts.known = static_cast<uint32_t>(known.size());

    for (const ListedPipeline& pipeline : known) {
        this->Ask(pipeline.desc, pipeline.unused + 1);
        this->m_knownPrograms.insert(pipeline.desc.vertex);
        this->m_knownPrograms.insert(pipeline.desc.pixel);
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

    if (!list.Write(this->m_listFile)) {
        CGxDevice::Log("Vulkan: the list of pipelines %s could not be written", this->m_listFile.c_str());
    }
}

/// Finds a program a draw may need, and makes its part.
void GamePipelines::MakeGuess(Lock& lock) {
    const Guess guess = std::move(this->m_guesses.front());
    this->m_guesses.pop_front();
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
        this->MakePart(lock, part);
    }
}

/**
 * Whether a guess is worth making: not when the draws find all they need, known from the file or by the driver, which would then
 * be busy with the guesses. It waits for the known programs, among which it may be. Under the lock.
 */
bool GamePipelines::Guesses() const {
    return this->m_restored && this->m_counts.linked && !this->m_guesses.empty();
}

/// Under the lock.
bool GamePipelines::HasWork() const {
    const bool restores = this->m_restore && this->m_backBuffer != TargetFormats();
    return restores || !this->m_wantedParts.empty() || this->Guesses() || !this->m_knownQueue.empty() || !this->m_replacements.empty();
}

void GamePipelines::Run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Lock lock(this->m_mutex);

    while (true) {
        this->m_work.wait(lock, [this] { return this->m_stop || this->HasWork(); });

        if (this->m_stop) {
            return;
        }

        this->m_busy++;

        if (!this->m_wantedParts.empty()) {
            Part& part = *this->m_wantedParts.front();
            this->m_wantedParts.pop_front();

            // The draw may have taken it back.
            if (part.stage == Stage::Queued) {
                this->MakePart(lock, part);
            }
        } else if (this->m_restore && this->m_backBuffer != TargetFormats()) {
            this->m_restore = false;
            this->Restore(lock);
        } else if (this->Guesses() && this->m_knownQueue.empty()) {
            this->MakeGuess(lock);
        } else {
            std::deque<Entry*>& queue = this->m_knownQueue.empty() ? this->m_replacements : this->m_knownQueue;
            Entry& entry = *queue.front();
            queue.pop_front();

            if (entry.stage == Stage::Queued) {
                this->MakeWhole(lock, entry);
                this->m_done.push_back(&entry);
            }
        }

        this->m_busy--;
    }
}

} // namespace GxVk
