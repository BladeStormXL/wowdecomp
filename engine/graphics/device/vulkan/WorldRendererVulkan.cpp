#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/device/vulkan/ScreenPasses.h"
#include <algorithm>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/world-programs/Formulas.h"

using namespace GxVk;

bool WorldRendererVulkan::Create() {
    if (!this->m_tables.Create(this->m_device.m_vk, this->m_device.m_frames)) {
        return false;
    }

    this->m_pipelines.Create(this->m_device.m_pipelines, this->m_device.m_drawState->pipelines);
    this->BackBufferChanged();
    this->SetSamplers();
    return true;
}

void WorldRendererVulkan::Destroy() {
    this->m_pipelines.Destroy();
    this->m_tables.Destroy();
}

void WorldRendererVulkan::EndFrame() {
    // Without a back buffer nothing is presented: what the tables use would wait for a submission that never comes.
    if (!this->m_device.m_context) {
        this->m_device.m_frames.Submit();
    }

    this->m_unready = {};
    this->m_tables.EndFrame();
    this->StartPipelines();
}

void WorldRendererVulkan::BackBufferChanged() {
    this->m_pipelines.Update(this->BackBufferFormats());
    this->m_pipelines.FinishStandIns();
}

TargetFormats WorldRendererVulkan::BackBufferFormats() const {
    return { this->m_device.m_color.format, this->m_device.m_depth.format, this->m_device.m_color.samples };
}

TargetFormats WorldRendererVulkan::CurrentFormats() const {
    if (this->m_device.m_prepass.passes) {
        return this->m_device.IPrepassFormats(*this->m_device.m_prepass.passes);
    }

    const CGxDeviceVulkan::Targets& current = this->m_device.m_targets;
    return { current.color.image ? current.color.image->format : VK_FORMAT_UNDEFINED, current.depth.image ? current.depth.image->format : VK_FORMAT_UNDEFINED, current.samples };
}

uint32_t WorldRendererVulkan::AddView(const ViewGpu& view) {
    return this->m_tables.AddView(view);
}

uint32_t WorldRendererVulkan::AddShadow(const ShadowGpu& shadow) {
    return this->m_tables.AddShadow(shadow);
}

uint32_t WorldRendererVulkan::AddLight(const LightGpu& light, std::span<const LocalLightGpu> locals) {
    return this->m_tables.AddLight(light, locals);
}

uint32_t WorldRendererVulkan::AddLights(std::span<LightGpu> lights, std::span<const LocalLightGpu> locals) {
    return this->m_tables.AddLights(lights, locals);
}

uint32_t WorldRendererVulkan::AddObjects(std::span<const ObjectGpu> objects) {
    return this->m_tables.AddObjects(objects);
}

uint32_t WorldRendererVulkan::AddParameters(std::span<const C4Vector> rows) {
    return this->m_tables.AddParameters(rows);
}

uint32_t WorldRendererVulkan::AddInstances(std::span<const InstanceGpu> instances) {
    return this->m_tables.AddInstances(instances);
}

bool WorldRendererVulkan::AddParticles(ParticleRoom& room, uint32_t particles, uint32_t emitters) {
    JOBS_ASSERT_SERIAL();
    return this->m_tables.AddParticles(room, particles, emitters);
}

bool WorldRendererVulkan::IsCurrent(const ParticleRoom& room) const {
    return this->m_tables.IsCurrent(room);
}

uint32_t WorldRendererVulkan::NumberInRecord(uint32_t number) const {
    return this->m_tables.Resolve(number);
}

MaterialNumber WorldRendererVulkan::CreateMaterial(const MaterialGpu& material) {
    return { this->m_tables.CreateMaterial(material) };
}

void WorldRendererVulkan::ReplaceMaterial(MaterialNumber& number, const MaterialGpu& material) {
    this->m_tables.DestroyMaterial(number.value);
    number.value = this->m_tables.CreateMaterial(material);
}

void WorldRendererVulkan::DestroyMaterial(MaterialNumber number) {
    this->m_tables.DestroyMaterial(number.value);
}

ParticleStyleNumber WorldRendererVulkan::CreateParticleStyle(std::span<const ParticleRowGpu> rows) {
    return { this->m_tables.CreateParticleStyle(rows) };
}

void WorldRendererVulkan::DestroyParticleStyle(ParticleStyleNumber number) {
    this->m_tables.DestroyParticleStyle(number.value);
}

uint32_t WorldRendererVulkan::TextureWord(CGxTex* texture) {
    uint32_t kind = 0;
    uint32_t number = 0;

    if (texture) {
        kind |= texture->m_flags.m_wrapU ? GXVK_SAMPLER_WRAP_U : 0;
        kind |= texture->m_flags.m_wrapV ? GXVK_SAMPLER_WRAP_V : 0;
        kind |= texture->m_format == GxTex_D24X8 ? GXVK_SAMPLER_COMPARE : 0;
        kind |= texture->m_format == GxTex_R32F ? GXVK_SAMPLER_NUMBERS : 0;

        texture->m_lastUsed.store(this->m_device.m_videoMemory.clock, std::memory_order_relaxed);
        const std::lock_guard lock(this->m_textureMutex);

        if (!texture->m_number) {
            texture->m_number = this->m_tables.CreateTexture();
            this->AddChanged(texture);
        }

        number = texture->m_number;
    }

    return number | kind << GXVK_TEXTURE_SAMPLER_SHIFT;
}

void WorldRendererVulkan::AddChanged(CGxTex* texture) {
    // A texture may change many times before a draw of the world looks at the list.
    if (!texture->m_numberChanged) {
        texture->m_numberChanged = true;
        this->m_changedTextures.push_back(texture);
        this->m_texturesChanged = true;
    }
}

void WorldRendererVulkan::TextureChanged(CGxTex* texture) {
    const std::lock_guard lock(this->m_textureMutex);
    this->AddChanged(texture);
}

void WorldRendererVulkan::TextureDestroyed(CGxTex* texture) {
    const std::lock_guard lock(this->m_textureMutex);

    if (texture->m_numberChanged) {
        std::erase(this->m_changedTextures, texture);
        texture->m_numberChanged = false;
    }

    this->m_tables.DestroyTexture(texture->m_number);
    texture->m_number = 0;
}

/**
 * Has the images of the textures that changed filled and in the table. One that has none, or no texels yet, is white until it
 * changes again.
 */
void WorldRendererVulkan::SyncTextures() {
    std::unique_lock lock(this->m_textureMutex);

    // Those that come back to the list meanwhile are for the next draw.
    for (size_t left = this->m_changedTextures.size(); left && !this->m_changedTextures.empty(); left--) {
        CGxTex* texture = this->m_changedTextures.front();
        this->m_changedTextures.pop_front();
        texture->m_numberChanged = false;

        // The function of the game that gives the texels may ask for others, change them, or destroy them: that of a character's
        // skin waits for files, and any of the functions called at the end of a file then runs. So the lock is not held, and the
        // others wait in the list, which one that is destroyed leaves.
        lock.unlock();
        const CGxDeviceVulkan::Texture* data = this->m_device.ITexture(texture);
        this->m_tables.SetTexture(texture->m_number, data ? data->slot : 0);
        lock.lock();

        // There was no memory for all of it.
        if (texture->m_needsUpdate) {
            this->AddChanged(texture);
        }
    }

    this->m_texturesChanged = !this->m_changedTextures.empty();
}

void WorldRendererVulkan::SetTextureFilter(EGxTexFilter filter, uint32_t anisotropy) {
    if (this->m_filter != filter || this->m_anisotropy != anisotropy) {
        this->m_filter = filter;
        this->m_anisotropy = anisotropy;
        this->SetSamplers();
    }
}

void WorldRendererVulkan::SetSamplers() {
    if (!this->m_device.m_textureState) {
        return;
    }

    for (uint32_t kind = 0; kind < GXVK_SAMPLER_KINDS; kind++) {
        const bool compare = kind & GXVK_SAMPLER_COMPARE;
        // A shadow map has no mips. What is mixed is the comparisons, never the depths.
        const EGxTexFilter filter = compare ? GxTex_Linear : kind & GXVK_SAMPLER_NUMBERS ? GxTex_Nearest : this->m_filter;
        this->m_tables.SetSampler(kind, this->m_device.ISampler(filter, kind & GXVK_SAMPLER_WRAP_U, kind & GXVK_SAMPLER_WRAP_V, this->m_anisotropy, compare));
    }
}

bool WorldRendererVulkan::PreparePipeline(const WorldPipeline& pipeline, bool standsIn) {
    return this->m_pipelines.Prepare(pipeline, standsIn);
}

void WorldRendererVulkan::StartPipelines() {
    JOBS_ASSERT_SERIAL();

    // Without a back buffer nobody knows what they are made for.
    if (this->m_device.m_context) {
        this->m_pipelines.Update(this->BackBufferFormats());
    }
}

void WorldRendererVulkan::FinishStandIns() {
    JOBS_ASSERT_SERIAL();

    // Without a back buffer they are made with the next one.
    if (this->m_device.m_context) {
        this->m_pipelines.FinishStandIns();
    }
}

uint32_t WorldRendererVulkan::GroundSampler(bool repeats) const {
    return repeats ? this->MaterialSampler(true, true) : this->m_device.ISampler(GxTex_Linear, false, false, 1, false);
}

uint32_t WorldRendererVulkan::MaterialSampler(bool wrapU, bool wrapV) const {
    return this->m_device.ISampler(this->m_filter, wrapU, wrapV, this->m_anisotropy, false);
}

bool WorldRendererVulkan::CanRecord() {
    CGxDeviceVulkan& device = this->m_device;

    if (!device.m_context || device.m_intF5C || !device.m_drawState) {
        return false;
    }

    if (this->m_texturesChanged) {
        this->SyncTextures();
    }

    // First: opening a command buffer forgets what the last one had.
    device.m_frames.Commands();
    device.ISyncArea();

    // The client's states are only sent with its own draws.
    if (device.m_appRenderStates[GxRs_ScissorTest].mDirty) {
        device.m_drawState->dirty |= CGxDeviceVulkan::DrawState::DIRTY_SCISSOR;
    }

    return true;
}

VkPipeline WorldRendererVulkan::Prepare(const WorldPipeline& pipeline, std::optional<uint32_t> standIn, WorldPush& push) {
    if (!push.view || !this->CanRecord()) {
        return VK_NULL_HANDLE;
    }

    const TargetFormats targets = this->CurrentFormats();
    std::optional<VkPipeline> found = standIn ? this->m_pipelines.TryGet(pipeline, targets) : this->m_pipelines.Get(pipeline, targets);
    bool standsIn = false;

    if (standIn && *standIn != pipeline.formula && !found.value_or(VK_NULL_HANDLE)) {
        WorldPipeline plainer = pipeline;
        plainer.formula = *standIn;
        found = this->m_pipelines.TryGet(plainer, targets);
        standsIn = true;
    }

    const VkPipeline handle = found.value_or(VK_NULL_HANDLE);
    push.tables.address = handle ? this->m_tables.Root() : 0;

    if (!push.tables.address) {
        return VK_NULL_HANDLE;
    }

    this->m_unready.plainer += standsIn;
    return handle;
}

bool WorldRendererVulkan::BeginStates(VkCommandBuffer commands, const WorldPipeline& pipeline) {
    CGxDeviceVulkan& device = this->m_device;
    device.IPassBegin();

    if (!device.m_inPass) {
        return false;
    }

    CGxDeviceVulkan::DrawState& state = *device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& bound = state.bound;

    // A new command buffer is told every state once.
    if (!bound.dynamic) {
        device.ISyncDynamicStates(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    }

    device.ISyncViewport(commands);
    bound.SetTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    bound.SetCulling(commands, static_cast<int32_t>(pipeline.culling));
    bound.SetDepth(commands, pipeline.depthTest, pipeline.depthWrite, pipeline.depthFunc);
    bound.SetDepthBias(commands, 0.0f, device.m_depthSlopeBias, device.m_vk.m_features.exactDepthBias);
    state.dirty |= CGxDeviceVulkan::DrawState::DIRTY_CULL | CGxDeviceVulkan::DrawState::DIRTY_DEPTH | CGxDeviceVulkan::DrawState::DIRTY_BIAS;
    return true;
}

bool WorldRendererVulkan::Begin(VkCommandBuffer commands, VkPipeline handle, const WorldPipeline& pipeline, const WorldPush& push, float blendFactor) {
    if (!this->BeginStates(commands, pipeline)) {
        return false;
    }

    CGxDeviceVulkan& device = this->m_device;
    CGxDeviceVulkan::DrawState& state = *device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
    bound.SetPipeline(commands, handle);

    if (pipeline.blend == GxBlend_ConstantAlpha) {
        bound.SetBlendFactor(commands, blendFactor);
        state.dirty |= CGxDeviceVulkan::DrawState::DIRTY_BLEND_FACTOR;
    }

    if (bound.world.tables.address != push.tables.address || bound.world.view != push.view || bound.world.pass != push.pass) {
        vkCmdPushConstants(commands, device.m_bindless.Layout(), CGxDeviceVulkan::DrawState::PUSH_STAGES, 0, offsetof(WorldPush, spare), &push);
        bound.world = push;
        state.pushMin = 0;
        state.pushMax = sizeof(Push);
    }

    return true;
}

bool WorldRendererVulkan::CanDraw(const WorldPipeline& pipeline) {
    JOBS_ASSERT_SERIAL();

    if (!this->m_device.m_context) {
        return false;
    }

    const bool ready = this->m_pipelines.TryGet(pipeline, this->CurrentFormats()).value_or(VK_NULL_HANDLE) != VK_NULL_HANDLE;
    this->m_unready.plainer += !ready;
    return ready;
}

bool WorldRendererVulkan::DrawWorld(const WorldDraw& draw, uint32_t firstInstance, uint32_t count) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;
    WorldPush push = {};
    push.view = this->m_tables.Resolve(draw.view);
    push.pass = draw.pass;
    const uint32_t instance = this->m_tables.Resolve(firstInstance);

    if (!instance || !count || !draw.vertices || !draw.indices || !draw.indexCount) {
        return false;
    }

    WorldPipeline wanted = draw.pipeline;
    const bool lacksLayers = ReadsTwoStreams(wanted.formula) && (!draw.layers || !device.IBufPlace(draw.layers).buffer);

    // There was no memory for its second stream: what stands in for it reads the first alone.
    if (lacksLayers && draw.standIn) {
        wanted.formula = *draw.standIn;
    }

    const bool twoStreams = ReadsTwoStreams(wanted.formula);
    const VkPipeline pipeline = lacksLayers && twoStreams ? VK_NULL_HANDLE : this->Prepare(wanted, draw.standIn, push);

    if (!pipeline) {
        this->m_unready.leftOut++;
        return false;
    }

    this->m_unready.plainer += lacksLayers;

    const VkCommandBuffer commands = device.m_frames.Commands();
    const CGxDeviceVulkan::BufferPlace vertices = device.IBufPlace(draw.vertices);
    const CGxDeviceVulkan::BufferPlace indices = device.IBufPlace(draw.indices);
    const CGxDeviceVulkan::BufferPlace layers = twoStreams ? device.IBufPlace(draw.layers) : CGxDeviceVulkan::BufferPlace();

    if (!vertices.buffer || !indices.buffer || (twoStreams && !layers.buffer) || !this->Begin(commands, pipeline, wanted, push, draw.blendFactor)) {
        this->m_unready.leftOut++;
        return false;
    }

    CGxDeviceVulkan::DrawState& state = *device.m_drawState;

    // The binding stays at the start of the pool, as for the other draws, which then share it. With a second stream that is
    // not possible: the two are not at the same number of vertices from the start of their pools.
    const VkDeviceSize stride = ::Buffer::s_vertexBufDesc[wanted.vertices].size;
    const VkDeviceSize before = twoStreams ? 0 : vertices.offset / stride;
    state.BindVertexBuffer(commands, 0, vertices.buffer, vertices.offset - before * stride, stride);

    if (twoStreams) {
        state.BindVertexBuffer(commands, 1, layers.buffer, layers.offset, sizeof(BuildingLayersVertex));
    }

    state.BindIndexBuffer(commands, indices.buffer, 0);
    vkCmdDrawIndexed(commands, draw.indexCount, count, static_cast<uint32_t>(indices.offset / sizeof(uint16_t)) + draw.firstIndex, static_cast<int32_t>(before) + draw.firstVertex, instance);

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, count * (draw.indexCount / 3));
#endif

    return true;
}

bool WorldRendererVulkan::JoinsParticles() const {
    return this->m_device.m_vk.m_features.dualSourceBlend;
}

bool WorldRendererVulkan::DrawParticles(const ParticleDraw& draw, uint32_t firstCommand, uint32_t count) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;
    WorldPush push = {};
    push.view = this->m_tables.Resolve(draw.view);
    const uint32_t command = this->m_tables.Resolve(firstCommand);

    if (!command || !count || !draw.indices || draw.pipeline.vertices != GxVertexBufferFormats_Last) {
        return false;
    }

    const VkPipeline pipeline = this->Prepare(draw.pipeline, std::nullopt, push);

    if (!pipeline) {
        return false;
    }

    const VkCommandBuffer commands = device.m_frames.Commands();
    const CGxDeviceVulkan::BufferPlace indices = device.IBufPlace(draw.indices);

    if (!indices.buffer || !this->Begin(commands, pipeline, draw.pipeline, push, 1.0f)) {
        return false;
    }

    // The commands count their indices from the first quad: whoever writes them does not know where the buffer is.
    device.m_drawState->BindIndexBuffer(commands, indices.buffer, indices.offset);
    const VkBuffer buffer = this->m_tables.ParticleCommands();
    const uint32_t most = device.m_vk.m_properties.limits.maxDrawIndirectCount;

    for (uint32_t first = 0; first < count; first += most) {
        const uint32_t draws = std::min(count - first, most);
        vkCmdDrawIndexedIndirect(commands, buffer, (command + first) * sizeof(ParticleCommand), draws, sizeof(ParticleCommand));
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, draw.triangles);
#endif

    return true;
}
