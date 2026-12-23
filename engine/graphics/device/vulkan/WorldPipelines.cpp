#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <string>
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/vulkan/StateTables.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "Shaders/ParticleJoinedPs.h"
#include "Shaders/ParticlePs.h"
#include "Shaders/ParticleVs.h"
#include "Shaders/WorldPs.h"
#include "Shaders/WorldVs.h"

namespace GxVk {

/// A key: the formula (16 bits), the vertex format (8 bits), the blend (7 bits), whether there are shadows, then the number of
/// the targets.
static constexpr uint32_t KEY_VERTICES_SHIFT = 16;
static constexpr uint32_t KEY_BLEND_SHIFT = 24;
static constexpr uint32_t KEY_SHADOW_SHIFT = 31;
static constexpr uint32_t KEY_TARGETS_SHIFT = 32;

static_assert(GXVK_FORMULAS <= 1 << KEY_VERTICES_SHIFT && GxBlends_Last <= 1 << (KEY_SHADOW_SHIFT - KEY_BLEND_SHIFT));

static bool IsOfParticles(uint32_t formula) {
    return formula == GXVK_FORMULA_PARTICLES || formula == GXVK_FORMULA_PARTICLES_JOINED;
}

/**
 * Debug feature: whether the environment variable WOW_VK_REFUSE_PARTICLES names a pipeline of the particles, which is then refused as
 * by a card without memory. It has the numbers of blends (EGxBlend) and "joined", separated by commas.
 */
static bool IsRefused([[maybe_unused]] const WorldPipeline& pipeline) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* value = IsOfParticles(pipeline.formula) ? getenv("WOW_VK_REFUSE_PARTICLES") : nullptr;
    const std::string name = pipeline.formula == GXVK_FORMULA_PARTICLES_JOINED ? "joined" : std::to_string(static_cast<int>(pipeline.blend));
    return value && ("," + std::string(value) + ",").find("," + name + ",") != std::string::npos;
#else
    return false;
#endif
}

bool WorldPipelines::Exists(const WorldPipeline& pipeline) {
    const bool hasVertices = pipeline.vertices < GxVertexBufferFormats_Last;
    return pipeline.formula < GXVK_FORMULAS && pipeline.blend < GxBlends_Last && hasVertices != IsOfParticles(pipeline.formula)
        && (pipeline.formula != GXVK_FORMULA_PARTICLES_JOINED || pipeline.blend == GxBlend_Alpha);
}

uint64_t WorldPipelines::Key(const WorldPipeline& pipeline, uint32_t targets) {
    return static_cast<uint64_t>(targets) << KEY_TARGETS_SHIFT | static_cast<uint64_t>(pipeline.shadow) << KEY_SHADOW_SHIFT | static_cast<uint64_t>(pipeline.blend) << KEY_BLEND_SHIFT
        | static_cast<uint64_t>(pipeline.vertices) << KEY_VERTICES_SHIFT | pipeline.formula;
}

WorldPipeline WorldPipelines::Pipeline(uint64_t key) {
    WorldPipeline pipeline;
    pipeline.formula = static_cast<uint32_t>(key & 0xFFFF);
    pipeline.vertices = static_cast<EGxVertexBufferFormat>(key >> KEY_VERTICES_SHIFT & 0xFF);
    pipeline.blend = static_cast<EGxBlend>(key >> KEY_BLEND_SHIFT & 0x7F);
    pipeline.shadow = key >> KEY_SHADOW_SHIFT & 1;
    return pipeline;
}

WorldPipelines::~WorldPipelines() {
    this->Destroy();
}

void WorldPipelines::Create(Pipelines& pipelines) {
    this->m_pipelines = &pipelines;
}

void WorldPipelines::Destroy() {
    if (this->m_thread.joinable()) {
        {
            const std::lock_guard lock(this->m_mutex);
            this->m_stop = true;
        }

        this->m_work.notify_one();
        this->m_thread.join();
    }

    if (!this->m_pipelines) {
        return;
    }

    const std::lock_guard lock(this->m_mutex);

    // Pipelines destroys them with its own.
    for (Entry* entry : this->m_done) {
        if (entry->stage == Stage::Made) {
            this->Take(*entry);
        }
    }

    this->m_pipelines = nullptr;
    this->m_stop = false;
    this->m_done.clear();
    this->m_queue.clear();
    this->m_asked.clear();
    this->m_entries.clear();
    this->m_backBuffer = NO_TARGETS;
    this->m_targets.clear();
    this->m_ready.clear();
    this->m_lastTargetsNumber = NO_TARGETS;
}

/// The entry of a key, made when there is none. Under the lock.
WorldPipelines::Entry& WorldPipelines::Find(uint64_t key) {
    std::unique_ptr<Entry>& entry = this->m_entries[key];

    if (!entry) {
        entry = std::make_unique<Entry>();
        const uint64_t known = Key(Pipeline(key), 0);

        if (std::find(this->m_known.begin(), this->m_known.end(), known) == this->m_known.end()) {
            this->m_known.push_back(known);
        }
    }

    return *entry;
}

bool WorldPipelines::Prepare(const WorldPipeline& pipeline) {
    if (!Exists(pipeline)) {
        return true;
    }

    const std::lock_guard lock(this->m_mutex);
    const uint64_t key = Key(pipeline, this->m_backBuffer);

    // Without a back buffer, only to be known: it is asked for when there is one.
    if (this->m_backBuffer == NO_TARGETS) {
        const uint64_t known = Key(pipeline, 0);

        if (std::find(this->m_known.begin(), this->m_known.end(), known) == this->m_known.end()) {
            this->m_known.push_back(known);
        }

        return false;
    }

    const bool asked = this->m_entries.contains(key);
    const Entry& entry = this->Find(key);

    if (!asked) {
        this->m_asked.push_back(key);
    }

    return entry.stage == Stage::Ready;
}

/**
 * Finds the programs of an entry and what else its pipeline is made of.
 */
void WorldPipelines::Describe(Entry& entry, uint64_t key) {
    const WorldPipeline pipeline = Pipeline(key);
    const TargetFormats& targets = this->m_targets[static_cast<size_t>(key >> KEY_TARGETS_SHIFT)];
    PipelineDesc& desc = entry.desc;
    const bool joined = pipeline.formula == GXVK_FORMULA_PARTICLES_JOINED;

    uint32_t constants[GXVK_WORLD_CONSTANTS] = {};
    constants[GXVK_WORLD_CONSTANT_FORMULA] = pipeline.formula;
    constants[GXVK_WORLD_CONSTANT_SHADOW] = pipeline.shadow;
    constants[GXVK_WORLD_CONSTANT_ALPHA_TEST] = pipeline.blend != GxBlend_Opaque;

    if (IsOfParticles(pipeline.formula)) {
        desc.vertex = this->m_pipelines->GetProgram(Shaders::ParticleVs, sizeof(Shaders::ParticleVs), "ParticleVs", constants, GXVK_WORLD_CONSTANTS);

        if (!joined) {
            desc.pixel = this->m_pipelines->GetProgram(Shaders::ParticlePs, sizeof(Shaders::ParticlePs), "ParticlePs", constants, GXVK_WORLD_CONSTANTS);
        } else if (this->m_pipelines->HasDualSourceBlend()) {
            desc.pixel = this->m_pipelines->GetProgram(Shaders::ParticleJoinedPs, sizeof(Shaders::ParticleJoinedPs), "ParticleJoinedPs", constants, GXVK_WORLD_CONSTANTS);
        }
    } else {
        const VertexBufDesc& vertices = ::Buffer::s_vertexBufDesc[pipeline.vertices];
        uint32_t inputs = 0;

        for (uint32_t i = 0; i < vertices.attribCount; i++) {
            const CGxVertexAttrib& attribute = vertices.attribs[i];
            const uint32_t location = ATTRIBUTE_LOCATIONS[attribute.m_attrib];
            desc.attributes[i] = { static_cast<uint8_t>(location), 0, static_cast<uint16_t>(attribute.m_offset), ATTRIBUTE_FORMATS[attribute.m_type] };
            inputs |= 1u << location;
        }

        constants[GXVK_WORLD_CONSTANT_INPUTS] = inputs;
        desc.attributeCount = vertices.attribCount;
        desc.vertex = this->m_pipelines->GetProgram(Shaders::WorldVs, sizeof(Shaders::WorldVs), "WorldVs", constants, GXVK_WORLD_CONSTANTS);
        desc.pixel = this->m_pipelines->GetProgram(Shaders::WorldPs, sizeof(Shaders::WorldPs), "WorldPs", constants, GXVK_WORLD_CONSTANTS);
    }

    desc.colorFormat = targets.color;
    desc.depthFormat = targets.depth;
    desc.samples = targets.samples;
    desc.blend = Blends(pipeline.blend);
    desc.source = desc.blend ? SOURCE_BLENDS[pipeline.blend] : VK_BLEND_FACTOR_ONE;
    desc.destination = joined ? VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR : desc.blend ? DESTINATION_BLENDS[pipeline.blend] : VK_BLEND_FACTOR_ZERO;

    if (desc.vertex && desc.pixel && IsRefused(pipeline)) {
        this->m_pipelines->Add(desc, { .result = VK_ERROR_OUT_OF_DEVICE_MEMORY });
    }

    if (!desc.vertex || !desc.pixel) {
        entry.stage = Stage::Ready;
    } else if (this->m_pipelines->Has(desc)) {
        entry.pipeline = this->m_pipelines->Get(desc);
        entry.stage = Stage::Ready;
    }
}

/// Takes what was made to Pipelines. Under the lock.
void WorldPipelines::Take(Entry& entry) {
    this->m_pipelines->Add(entry.desc, entry.made);
    entry.pipeline = this->m_pipelines->Get(entry.desc);
    entry.stage = Stage::Ready;
}

uint32_t WorldPipelines::FindTargets(const TargetFormats& targets) {
    if (this->m_lastTargetsNumber != NO_TARGETS && this->m_lastTargets == targets) {
        return this->m_lastTargetsNumber;
    }

    const auto found = std::find(this->m_targets.begin(), this->m_targets.end(), targets);
    this->m_lastTargetsNumber = static_cast<uint32_t>(std::distance(this->m_targets.begin(), found));
    this->m_lastTargets = targets;

    if (found == this->m_targets.end()) {
        this->m_targets.push_back(targets);
    }

    return this->m_lastTargetsNumber;
}

void WorldPipelines::Update(const TargetFormats& backBuffer) {
    if (!this->m_pipelines) {
        return;
    }

    const uint32_t targets = this->FindTargets(backBuffer);
    const std::lock_guard lock(this->m_mutex);

    if (this->m_backBuffer != targets) {
        this->m_backBuffer = targets;

        for (const uint64_t known : this->m_known) {
            const uint64_t key = Key(Pipeline(known), targets);

            if (!this->m_entries.contains(key)) {
                this->m_asked.push_back(key);
            }
        }
    }

    for (Entry* entry : this->m_done) {
        if (entry->stage == Stage::Made) {
            this->Take(*entry);
        }
    }

    this->m_done.clear();

    for (const uint64_t key : this->m_asked) {
        Entry& entry = this->Find(key);

        // A draw may have been first.
        if (entry.stage != Stage::Asked) {
            continue;
        }

        this->Describe(entry, key);

        if (entry.stage == Stage::Asked) {
            entry.stage = Stage::Queued;
            this->m_queue.push_back(&entry);
        }
    }

    this->m_asked.clear();

    if (!this->m_queue.empty()) {
        if (!this->m_thread.joinable()) {
            this->m_thread = std::thread(&WorldPipelines::Run, this);
        }

        this->m_work.notify_one();
    }
}

void WorldPipelines::Run() {
    std::unique_lock lock(this->m_mutex);

    while (true) {
        this->m_work.wait(lock, [this] { return this->m_stop || !this->m_queue.empty(); });

        if (this->m_stop) {
            return;
        }

        Entry& entry = *this->m_queue.front();
        this->m_queue.pop_front();

        // A draw made it itself.
        if (entry.stage != Stage::Queued) {
            continue;
        }

        entry.stage = Stage::Making;
        lock.unlock();
        const Pipelines::Made made = this->m_pipelines->Make(entry.desc);
        lock.lock();
        entry.made = made;
        entry.stage = Stage::Made;
        this->m_done.push_back(&entry);
        this->m_made.notify_all();
    }
}

VkPipeline WorldPipelines::Get(const WorldPipeline& pipeline, const TargetFormats& targets) {
    if (!this->m_pipelines || !Exists(pipeline)) {
        return VK_NULL_HANDLE;
    }

    const uint64_t key = Key(pipeline, this->FindTargets(targets));
    const auto found = this->m_ready.find(key);

    if (found != this->m_ready.end()) {
        return found->second;
    }

    std::unique_lock lock(this->m_mutex);
    Entry& entry = this->Find(key);

    if (entry.stage == Stage::Asked) {
        this->Describe(entry, key);
    }

    if (entry.stage == Stage::Asked || entry.stage == Stage::Queued) {
        // Not under the lock: it can take long, and others may ask for theirs. The thread leaves this one alone.
        entry.stage = Stage::Making;
        lock.unlock();
        const VkPipeline made = this->m_pipelines->Get(entry.desc);
        lock.lock();
        entry.pipeline = made;
        entry.stage = Stage::Ready;
    }

    this->m_made.wait(lock, [&entry] { return entry.stage != Stage::Making; });

    if (entry.stage == Stage::Made) {
        this->Take(entry);
    }

    this->m_ready.emplace(key, entry.pipeline);
    return entry.pipeline;
}

} // namespace GxVk
