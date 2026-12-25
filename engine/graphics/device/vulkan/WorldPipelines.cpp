#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <span>
#include <string>
#include <utility>
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/vulkan/StateTables.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "Shaders/ModelDepthPs.h"
#include "Shaders/ModelDepthVs.h"
#include "Shaders/ModelPs.h"
#include "Shaders/ModelVs.h"
#include "Shaders/ParticleJoinedPs.h"
#include "Shaders/ParticlePs.h"
#include "Shaders/ParticleVs.h"
#include "Shaders/WorldPs.h"
#include "Shaders/WorldTwoStreamsPs.h"
#include "Shaders/WorldTwoStreamsVs.h"
#include "Shaders/WorldDepthVs.h"
#include "Shaders/WorldDepthPs.h"
#include "Shaders/WorldTwoStreamsDepthVs.h"
#include "Shaders/WorldTwoStreamsDepthPs.h"
#include "Shaders/WorldVs.h"

namespace GxVk {

/// A key: the formula (16 bits), the vertex format (8 bits), the blend (7 bits), whether there are shadows, the number of the
/// targets (16 bits), then what is left out of the vertices (16 bits).
static constexpr uint32_t KEY_VERTICES_SHIFT = 16;
static constexpr uint32_t KEY_BLEND_SHIFT = 24;
static constexpr uint32_t KEY_SHADOW_SHIFT = 31;
static constexpr uint32_t KEY_TARGETS_SHIFT = 32;
static constexpr uint32_t KEY_UNREAD_SHIFT = 48;

static_assert(GXVK_INPUTS <= 64 - KEY_UNREAD_SHIFT);
static_assert(GXVK_FORMULAS <= 1 << KEY_VERTICES_SHIFT && GxBlends_Last <= 1 << (KEY_SHADOW_SHIFT - KEY_BLEND_SHIFT));

static bool IsOfParticles(uint32_t formula) {
    return formula == GXVK_FORMULA_PARTICLES || formula == GXVK_FORMULA_PARTICLES_JOINED;
}

static bool IsOfModels(uint32_t formula) {
    return formula >= GXVK_FORMULA_MODELS_FIRST && formula <= GXVK_FORMULA_MODELS_LAST;
}

static bool IsOfNewerBuildings(uint32_t formula) {
    return formula >= GXVK_FORMULA_BUILDINGS_FIRST && formula <= GXVK_FORMULA_BUILDINGS_LAST;
}

/**
 * Debug feature: whether an environment variable names a pipeline, which is then refused as by a driver that cannot make it. Names are
 * separated by commas. WOW_VK_REFUSE_PARTICLES has the numbers of blends (EGxBlend) and "joined", WOW_VK_REFUSE_BUILDINGS those of
 * the formulas of the newer buildings (GXVK_FORMULA_BUILDING_*).
 */
static bool IsRefused([[maybe_unused]] const WorldPipeline& pipeline) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const bool ofBuildings = IsOfNewerBuildings(pipeline.formula);
    const char* value = ofBuildings ? getenv("WOW_VK_REFUSE_BUILDINGS") : IsOfParticles(pipeline.formula) ? getenv("WOW_VK_REFUSE_PARTICLES") : nullptr;
    const std::string name = pipeline.formula == GXVK_FORMULA_PARTICLES_JOINED ? "joined" : std::to_string(ofBuildings ? pipeline.formula : static_cast<uint32_t>(pipeline.blend));
    return value && ("," + std::string(value) + ",").find("," + name + ",") != std::string::npos;
#else
    return false;
#endif
}

/**
 * Debug feature: how long a thread waits before it makes a pipeline. The environment variable WOW_VK_SLOW_BUILDINGS has the
 * milliseconds for each of the newer buildings, and ",plain" after them has the one that stands in for the others wait too. Those a
 * former session drew do not wait.
 */
static std::chrono::milliseconds Delay([[maybe_unused]] uint32_t formula) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* value = IsOfNewerBuildings(formula) ? getenv("WOW_VK_SLOW_BUILDINGS") : nullptr;
    const bool waits = value && (formula != GXVK_FORMULA_BUILDING_ONE_LAYER || strstr(value, ",plain"));
    return std::chrono::milliseconds(waits ? atoi(value) : 0);
#else
    return {};
#endif
}

bool WorldPipelines::Exists(const WorldPipeline& pipeline) {
    const bool hasVertices = pipeline.vertices < GxVertexBufferFormats_Last;
    return pipeline.formula < GXVK_FORMULAS && pipeline.blend < GxBlends_Last && hasVertices != IsOfParticles(pipeline.formula)
        && (pipeline.formula != GXVK_FORMULA_PARTICLES_JOINED || pipeline.blend == GxBlend_Alpha) && (!IsOfModels(pipeline.formula) || pipeline.vertices == GxVBF_PBNT2);
}

uint64_t WorldPipelines::Key(const WorldPipeline& pipeline, uint32_t targets) {
    return static_cast<uint64_t>(pipeline.unread) << KEY_UNREAD_SHIFT | static_cast<uint64_t>(targets) << KEY_TARGETS_SHIFT | static_cast<uint64_t>(pipeline.shadow) << KEY_SHADOW_SHIFT | static_cast<uint64_t>(pipeline.blend) << KEY_BLEND_SHIFT
        | static_cast<uint64_t>(pipeline.vertices) << KEY_VERTICES_SHIFT | pipeline.formula;
}

WorldPipeline WorldPipelines::Pipeline(uint64_t key) {
    WorldPipeline pipeline;
    pipeline.formula = static_cast<uint32_t>(key & 0xFFFF);
    pipeline.vertices = static_cast<EGxVertexBufferFormat>(key >> KEY_VERTICES_SHIFT & 0xFF);
    pipeline.blend = static_cast<EGxBlend>(key >> KEY_BLEND_SHIFT & 0x7F);
    pipeline.shadow = key >> KEY_SHADOW_SHIFT & 1;
    pipeline.unread = static_cast<uint32_t>(key >> KEY_UNREAD_SHIFT);
    return pipeline;
}

std::vector<uint32_t> WorldPipelines::FindWords(uint64_t hash) {
    using Words = std::span<const uint32_t>;
    static const std::array MODULES = [] {
        std::array modules = { Words(Shaders::WorldVs), Words(Shaders::WorldPs), Words(Shaders::WorldTwoStreamsVs), Words(Shaders::WorldTwoStreamsPs), Words(Shaders::ModelVs), Words(Shaders::ModelPs),
            Words(Shaders::ParticleVs), Words(Shaders::ParticlePs), Words(Shaders::ParticleJoinedPs), Words(Shaders::WorldDepthVs), Words(Shaders::WorldDepthPs), Words(Shaders::WorldTwoStreamsDepthVs),
            Words(Shaders::WorldTwoStreamsDepthPs), Words(Shaders::ModelDepthVs), Words(Shaders::ModelDepthPs) };
        std::array<std::pair<uint64_t, Words>, modules.size()> hashed;
        std::ranges::transform(modules, hashed.begin(), [](Words words) { return std::pair(Pipelines::Hash(words.data(), words.size_bytes()), words); });
        return hashed;
    }();
    const auto found = std::ranges::find(MODULES, hash, &std::pair<uint64_t, Words>::first);
    return found == MODULES.end() ? std::vector<uint32_t>() : std::vector<uint32_t>(found->second.begin(), found->second.end());
}

WorldPipelines::~WorldPipelines() {
    this->Destroy();
}

void WorldPipelines::Create(Pipelines& pipelines, GamePipelines& makers) {
    this->m_pipelines = &pipelines;
    this->m_makers = &makers;
}

void WorldPipelines::Destroy() {
    if (!this->m_pipelines) {
        return;
    }

    const std::lock_guard lock(this->m_mutex);
    this->Forget();
    this->m_pipelines = nullptr;
    this->m_makers = nullptr;
    this->m_entries.clear();
    this->m_backBuffer = NO_TARGETS;
    this->m_targets.clear();
    this->m_ready.clear();
    this->m_lastTargetsNumber = NO_TARGETS;
}

/// Keeps a key without its targets, for the next ones. Under the lock.
void WorldPipelines::Know(uint64_t known) {
    if (std::find(this->m_known.begin(), this->m_known.end(), known) == this->m_known.end()) {
        this->m_known.push_back(known);
    }
}

/// Leaves out what nobody makes yet: whoever needs it asks again. Under the lock.
void WorldPipelines::Forget() {
    for (const Entry* entry : this->m_queued) {
        this->m_makers->Forget(entry->desc);
    }

    std::erase_if(this->m_entries, [](const auto& entry) { return entry.second->stage == Stage::Asked || entry.second->stage == Stage::Queued; });
    this->m_asked.clear();
    this->m_queued.clear();
}

/// The entry of a key, made when there is none. Under the lock.
WorldPipelines::Entry& WorldPipelines::Find(uint64_t key) {
    std::unique_ptr<Entry>& entry = this->m_entries[key];

    if (!entry) {
        entry = std::make_unique<Entry>();
        this->Know(Key(Pipeline(key), 0));
    }

    return *entry;
}

bool WorldPipelines::Prepare(const WorldPipeline& pipeline, bool standsIn) {
    if (!Exists(pipeline)) {
        return true;
    }

    const std::lock_guard lock(this->m_mutex);
    const uint64_t key = Key(pipeline, this->m_backBuffer);
    const uint64_t known = Key(pipeline, 0);

    if (standsIn && std::find(this->m_standIns.begin(), this->m_standIns.end(), known) == this->m_standIns.end()) {
        this->m_standIns.push_back(known);
    }

    // Without a back buffer, only to be known: it is asked for when there is one.
    if (this->m_backBuffer == NO_TARGETS) {
        this->Know(known);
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
    const TargetFormats& targets = this->m_targets[static_cast<size_t>(key >> KEY_TARGETS_SHIFT & 0xFFFF)];
    PipelineDesc& desc = entry.desc;
    entry.formula = pipeline.formula;
    const bool joined = pipeline.formula == GXVK_FORMULA_PARTICLES_JOINED;

    uint32_t constants[GXVK_WORLD_CONSTANTS] = {};
    constants[GXVK_WORLD_CONSTANT_FORMULA] = pipeline.formula;
    constants[GXVK_WORLD_CONSTANT_SHADOW] = pipeline.shadow;
    constants[GXVK_WORLD_CONSTANT_ALPHA_TEST] = pipeline.blend != GxBlend_Opaque;

    // The prepass of the passes over the screen: the distance and the normal in place of a colour. The particles have no program
    // for it.
    const bool depthNormals = targets.more[0] != VK_FORMAT_UNDEFINED;

    if (depthNormals && IsOfParticles(pipeline.formula)) {
        // Nothing draws them there.
    } else if (IsOfParticles(pipeline.formula)) {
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

        constants[GXVK_WORLD_CONSTANT_INPUTS] = inputs & ~pipeline.unread;
        desc.attributeCount = vertices.attribCount;

        if (ReadsTwoStreams(pipeline.formula)) {
            desc.attributes[desc.attributeCount++] = { GXVK_INPUT_TEXCOORD0 + 2, 1, offsetof(BuildingLayersVertex, texcoords), VK_FORMAT_R32G32_SFLOAT };
            desc.attributes[desc.attributeCount++] = { GXVK_INPUT_TEXCOORD0 + 3, 1, offsetof(BuildingLayersVertex, texcoords) + sizeof(C2Vector), VK_FORMAT_R32G32_SFLOAT };
            desc.attributes[desc.attributeCount++] = { GXVK_INPUT_LAYERS, 1, offsetof(BuildingLayersVertex, weights), VK_FORMAT_B8G8R8A8_UNORM };

            if (depthNormals) {
                desc.vertex = this->m_pipelines->GetProgram(Shaders::WorldTwoStreamsDepthVs, sizeof(Shaders::WorldTwoStreamsDepthVs), "WorldVs", constants, GXVK_WORLD_CONSTANTS);
                desc.pixel = this->m_pipelines->GetProgram(Shaders::WorldTwoStreamsDepthPs, sizeof(Shaders::WorldTwoStreamsDepthPs), "WorldDepthPs", constants, GXVK_WORLD_CONSTANTS);
            } else {
                desc.vertex = this->m_pipelines->GetProgram(Shaders::WorldTwoStreamsVs, sizeof(Shaders::WorldTwoStreamsVs), "WorldVs", constants, GXVK_WORLD_CONSTANTS);
                desc.pixel = this->m_pipelines->GetProgram(Shaders::WorldTwoStreamsPs, sizeof(Shaders::WorldTwoStreamsPs), "WorldPs", constants, GXVK_WORLD_CONSTANTS);
            }
        } else if (IsOfModels(pipeline.formula) && depthNormals) {
            desc.vertex = this->m_pipelines->GetProgram(Shaders::ModelDepthVs, sizeof(Shaders::ModelDepthVs), "ModelVs", constants, GXVK_WORLD_CONSTANTS);
            desc.pixel = this->m_pipelines->GetProgram(Shaders::ModelDepthPs, sizeof(Shaders::ModelDepthPs), "ModelDepthPs", constants, GXVK_WORLD_CONSTANTS);
        } else if (IsOfModels(pipeline.formula)) {
            desc.vertex = this->m_pipelines->GetProgram(Shaders::ModelVs, sizeof(Shaders::ModelVs), "ModelVs", constants, GXVK_WORLD_CONSTANTS);
            desc.pixel = this->m_pipelines->GetProgram(Shaders::ModelPs, sizeof(Shaders::ModelPs), "ModelPs", constants, GXVK_WORLD_CONSTANTS);
        } else if (depthNormals) {
            desc.vertex = this->m_pipelines->GetProgram(Shaders::WorldDepthVs, sizeof(Shaders::WorldDepthVs), "WorldVs", constants, GXVK_WORLD_CONSTANTS);
            desc.pixel = this->m_pipelines->GetProgram(Shaders::WorldDepthPs, sizeof(Shaders::WorldDepthPs), "WorldDepthPs", constants, GXVK_WORLD_CONSTANTS);
        } else {
            desc.vertex = this->m_pipelines->GetProgram(Shaders::WorldVs, sizeof(Shaders::WorldVs), "WorldVs", constants, GXVK_WORLD_CONSTANTS);
            desc.pixel = this->m_pipelines->GetProgram(Shaders::WorldPs, sizeof(Shaders::WorldPs), "WorldPs", constants, GXVK_WORLD_CONSTANTS);
        }
    }

    desc.SetTargets(targets);
    desc.blend = Blends(pipeline.blend) && !depthNormals;
    desc.source = desc.blend ? SOURCE_BLENDS[pipeline.blend] : VK_BLEND_FACTOR_ONE;
    desc.destination = joined ? VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR : desc.blend ? DESTINATION_BLENDS[pipeline.blend] : VK_BLEND_FACTOR_ZERO;

    if (desc.vertex && desc.pixel && IsRefused(pipeline)) {
        this->m_pipelines->Add(desc, { .result = VK_ERROR_UNKNOWN });
    }

    if (!desc.vertex || !desc.pixel) {
        entry.stage = Stage::Ready;
    } else if (this->m_pipelines->Has(desc)) {
        entry.pipeline = this->m_pipelines->Get(desc);
        entry.stage = Stage::Ready;
    }
}

/**
 * Has the threads make a pipeline, once or more. Under the lock.
 *
 * @param first  before those that no draw needs yet
 * @return whether it is made now
 */
bool WorldPipelines::Ask(Entry& entry, bool first) {
    if (this->m_makers->Ask(entry.desc, first, Delay(entry.formula))) {
        entry.pipeline = this->m_pipelines->Get(entry.desc);
        entry.stage = Stage::Ready;
    }

    return entry.stage == Stage::Ready;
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
        this->Forget();

        for (const uint64_t known : this->m_known) {
            const uint64_t key = Key(Pipeline(known), targets);

            if (!this->m_entries.contains(key)) {
                this->m_asked.push_back(key);
            }
        }
    }

    std::erase_if(this->m_queued, [this](Entry* entry) { return entry->stage == Stage::Ready || this->Ask(*entry, false); });

    for (const uint64_t key : this->m_asked) {
        Entry& entry = this->Find(key);

        // A draw may have been first.
        if (entry.stage != Stage::Asked) {
            continue;
        }

        this->Describe(entry, key);

        if (entry.stage == Stage::Asked && !this->Ask(entry, entry.wanted)) {
            entry.stage = Stage::Queued;
            this->m_queued.push_back(&entry);
        }
    }

    this->m_asked.clear();
}

void WorldPipelines::FinishStandIns() {
    std::vector<uint64_t> standIns;

    {
        const std::lock_guard lock(this->m_mutex);

        if (this->m_backBuffer == NO_TARGETS) {
            return;
        }

        standIns = this->m_standIns;
    }

    for (const uint64_t known : standIns) {
        this->Get(Pipeline(known), this->m_targets[this->m_backBuffer]);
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

#ifdef WOWDECOMP_DEBUG_FEATURES
    const auto start = std::chrono::steady_clock::now();
#endif

    std::unique_lock lock(this->m_mutex);
    Entry& entry = this->Find(key);

    if (entry.stage == Stage::Asked) {
        this->Describe(entry, key);
    }

    if (entry.desc.vertex && entry.desc.pixel) {
        // Not under the lock: it can take long, and others may ask for theirs.
        lock.unlock();
        const std::optional<VkPipeline> made = this->m_makers->Finish(entry.desc);
        lock.lock();

        if (!made) {
            // The driver has no memory for it: this draw goes without, and the threads are asked again.
            if (entry.stage == Stage::Asked) {
                entry.stage = Stage::Queued;
                this->m_queued.push_back(&entry);
            }

            return VK_NULL_HANDLE;
        }

        entry.pipeline = *made;
        entry.stage = Stage::Ready;
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_PipelineMicroseconds, static_cast<uint32_t>(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count()));
#endif

    this->m_ready.emplace(key, entry.pipeline);
    return entry.pipeline;
}

std::optional<VkPipeline> WorldPipelines::TryGet(const WorldPipeline& pipeline, const TargetFormats& targets) {
    if (!this->m_pipelines || !Exists(pipeline)) {
        return VK_NULL_HANDLE;
    }

    const uint64_t key = Key(pipeline, this->FindTargets(targets));
    const auto found = this->m_ready.find(key);

    if (found != this->m_ready.end()) {
        return found->second;
    }

    const std::lock_guard lock(this->m_mutex);
    const bool asked = this->m_entries.contains(key);
    Entry& entry = this->Find(key);

    if (!asked) {
        this->m_asked.push_back(key);
    }

    if (entry.stage == Stage::Queued) {
        this->Ask(entry, !entry.wanted);
    }

    entry.wanted = true;

    if (entry.stage != Stage::Ready) {
        return std::nullopt;
    }

    // It is there: this only says that it is drawn.
    if (entry.pipeline) {
        this->m_makers->Finish(entry.desc);
    }

    this->m_ready.emplace(key, entry.pipeline);
    return entry.pipeline;
}

} // namespace GxVk
