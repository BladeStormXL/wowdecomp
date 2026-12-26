#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "engine/graphics/device/vulkan/ProgramNeeds.h"

namespace GxVk {

/**
 * Debug feature: which pipelines their owner has another for the driver refuses. WOW_VK_REFUSE_GROUND is "all", or the number of the
 * color format of those.
 */
static bool IsRefused([[maybe_unused]] bool canBeRefused, [[maybe_unused]] const PipelineDesc& desc) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* const refused = canBeRefused ? getenv("WOW_VK_REFUSE_GROUND") : nullptr;
    return refused && *refused && (strcmp(refused, "all") == 0 || atoi(refused) == desc.colorFormat);
#else
    return false;
#endif
}

GroundPipelines::~GroundPipelines() {
    this->Destroy();
}

void GroundPipelines::Create(Pipelines& pipelines) {
    this->m_pipelines = &pipelines;
}

void GroundPipelines::Destroy() {
    if (this->m_thread.joinable()) {
        {
            const std::lock_guard lock(this->m_mutex);
            this->m_stop = true;
        }

        this->m_work.notify_one();
        this->m_thread.join();
    }

    // What was made and not taken belongs to nobody else yet.
    for (Entry& entry : this->m_entries) {
        if (entry.spirv.empty() && !LacksMemory(entry.result.result)) {
            this->Take(entry);
        }
    }

    this->m_entries.clear();
    this->m_queue.clear();
    this->m_later.clear();
    this->m_stop = false;
    this->m_pipelines = nullptr;
}

VkPipeline GroundPipelines::Get(const PipelineDesc& desc, bool* refused, bool ahead) {
    auto entry = std::find_if(this->m_entries.begin(), this->m_entries.end(), [&desc](const Entry& other) { return !other.compute && other.spirv.empty() && other.desc == desc; });

    if (entry == this->m_entries.end()) {
        this->m_entries.emplace_back().desc = desc;
        this->m_entries.back().canBeRefused = refused != nullptr;
        this->m_entries.back().ahead = ahead;
        this->Ask(this->m_entries.back());
        return VK_NULL_HANDLE;
    }

    if (entry->ahead && !ahead) {
        this->Hurry(*entry);
    }

    const VkPipeline pipeline = this->Take(*entry);

    if (refused) {
        *refused = entry->refused;
    }

    return pipeline;
}

VkPipeline GroundPipelines::GetCompute(const Program* program, const ComputeOptions& options, bool* refused) {
    auto entry = std::find_if(this->m_entries.begin(), this->m_entries.end(), [program](const Entry& other) { return other.compute == program; });

    if (entry == this->m_entries.end()) {
        this->m_entries.emplace_back().compute = program;
        this->m_entries.back().options = options;
        this->Ask(this->m_entries.back());
        return VK_NULL_HANDLE;
    }

    const VkPipeline pipeline = this->Take(*entry);

    if (refused) {
        *refused = entry->refused;
    }

    return pipeline;
}

std::optional<const Program*> GroundPipelines::GetProgram(std::span<const uint32_t> spirv) {
    const auto entry = std::ranges::find_if(this->m_entries, [spirv](const Entry& other) { return !other.spirv.empty() && other.spirv.data() == spirv.data(); });

    if (entry == this->m_entries.end()) {
        this->m_entries.emplace_back().spirv = spirv;
        this->Ask(this->m_entries.back());
        return std::nullopt;
    }

    if (!entry->ready) {
        const std::lock_guard lock(this->m_mutex);
        entry->ready = entry->made;
    }

    return entry->ready ? std::optional(entry->program) : std::nullopt;
}

uint32_t GroundPipelines::Waiting() const {
    const std::lock_guard lock(this->m_mutex);
    return static_cast<uint32_t>(std::count_if(this->m_entries.begin(), this->m_entries.end(), [](const Entry& entry) { return !entry.ready && !entry.made; }));
}

VkPipeline GroundPipelines::Take(Entry& entry) {
    if (!entry.ready) {
        const std::lock_guard lock(this->m_mutex);

        if (entry.made && LacksMemory(entry.result.result)) {
            if (!entry.lacked++) {
                Check(entry.result.result, "vkCreateGraphicsPipelines or vkCreateComputePipelines (drawn with programs of others)");
            } else if (entry.lacked > LACK_CALLS) {
                entry.lacked = 0;
                entry.made = false;
                this->m_queue.push_back(&entry);
                this->m_work.notify_one();
            }

            return VK_NULL_HANDLE;
        }

        entry.ready = entry.made;

        if (entry.ready && entry.compute) {
            this->m_pipelines->AddCompute(entry.compute, entry.result);
            entry.pipeline = this->m_pipelines->GetCompute(entry.compute, entry.options);
            entry.refused = !entry.pipeline;
        } else if (entry.ready && entry.canBeRefused && entry.result.result != VK_SUCCESS) {
            entry.refused = true;
        } else if (entry.ready) {
            this->m_pipelines->Add(entry.desc, entry.result);
            entry.pipeline = this->m_pipelines->Get(entry.desc);
        }
    }

    return entry.pipeline;
}

void GroundPipelines::Ask(Entry& entry) {
    {
        const std::lock_guard lock(this->m_mutex);
        (entry.ahead ? this->m_later : this->m_queue).push_back(&entry);
    }

    if (!this->m_thread.joinable()) {
        this->m_thread = std::thread([this] { this->Run(); });
    }

    this->m_work.notify_one();
}

void GroundPipelines::Hurry(Entry& entry) {
    entry.ahead = false;
    const std::lock_guard lock(this->m_mutex);
    const auto place = std::ranges::find(this->m_later, &entry);

    // One that is not there is made, or being made.
    if (place != this->m_later.end()) {
        this->m_later.erase(place);
        this->m_queue.push_back(&entry);
    }
}

void GroundPipelines::Run() {
    std::unique_lock lock(this->m_mutex);

    while (true) {
        this->m_work.wait(lock, [this] { return this->m_stop || !this->m_queue.empty() || !this->m_later.empty(); });

        if (this->m_stop) {
            return;
        }

        std::deque<Entry*>& queue = this->m_queue.empty() ? this->m_later : this->m_queue;
        Entry& entry = *queue.front();
        queue.pop_front();
        lock.unlock();

        if (!entry.spirv.empty()) {
            const bool canRun = HasNeeds(this->m_pipelines->GetFeatures(), entry.spirv);
            entry.program = canRun ? this->m_pipelines->GetProgram(entry.spirv.data(), entry.spirv.size_bytes(), "main", nullptr, 0) : nullptr;
            lock.lock();
            entry.made = true;
            continue;
        }

        const Pipelines::Made made = entry.compute ? this->m_pipelines->MakeCompute(entry.compute, entry.options)
            : IsRefused(entry.canBeRefused, entry.desc) ? Pipelines::Made{ VK_NULL_HANDLE, VK_ERROR_UNKNOWN } : this->m_pipelines->Make(entry.desc);
        lock.lock();
        entry.result = made;
        entry.made = true;
    }
}

} // namespace GxVk
