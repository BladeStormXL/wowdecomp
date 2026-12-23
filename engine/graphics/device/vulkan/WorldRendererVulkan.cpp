#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include <algorithm>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/vulkan/DrawState.h"

using namespace GxVk;

bool WorldRendererVulkan::Create() {
    if (!this->m_tables.Create(this->m_device.m_vk, this->m_device.m_frames)) {
        return false;
    }

    this->m_pipelines.Create(this->m_device.m_pipelines);
    this->m_pipelines.Update(this->BackBufferFormats());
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

    this->m_tables.EndFrame();
    this->m_pipelines.Update(this->BackBufferFormats());
}

TargetFormats WorldRendererVulkan::BackBufferFormats() const {
    return { this->m_device.m_color.format, this->m_device.m_depth.format, this->m_device.m_color.samples };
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

uint32_t WorldRendererVulkan::AddObjects(std::span<const ObjectGpu> objects) {
    return this->m_tables.AddObjects(objects);
}

uint32_t WorldRendererVulkan::AddParameters(std::span<const C4Vector> rows) {
    return this->m_tables.AddParameters(rows);
}

uint32_t WorldRendererVulkan::AddInstances(std::span<const InstanceGpu> instances) {
    return this->m_tables.AddInstances(instances);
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

uint32_t WorldRendererVulkan::TextureWord(CGxTex* texture) {
    uint32_t kind = 0;
    uint32_t number = 0;

    if (texture) {
        kind |= texture->m_flags.m_wrapU ? GXVK_SAMPLER_WRAP_U : 0;
        kind |= texture->m_flags.m_wrapV ? GXVK_SAMPLER_WRAP_V : 0;
        kind |= texture->m_format == GxTex_D24X8 ? GXVK_SAMPLER_COMPARE : 0;
        kind |= texture->m_format == GxTex_R32F ? GXVK_SAMPLER_NUMBERS : 0;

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

bool WorldRendererVulkan::PreparePipeline(const WorldPipeline& pipeline) {
    return this->m_pipelines.Prepare(pipeline);
}

/**
 * In two parts, as the other draws: what may record an upload or close the pass, then the commands for what differs from the
 * command buffer's state. The states it shares with the other draws are dirty for them afterwards.
 */
void WorldRendererVulkan::DrawWorld(const WorldDraw& draw, uint32_t firstInstance, uint32_t count) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;
    WorldPush push = {};
    push.view = this->m_tables.Resolve(draw.view);
    push.pass = draw.pass;
    const uint32_t instance = this->m_tables.Resolve(firstInstance);

    if (!device.m_context || device.m_intF5C || !device.m_drawState || !push.view || !instance || !count || !draw.vertices || !draw.indices || !draw.indexCount) {
        return;
    }

    if (this->m_texturesChanged) {
        this->SyncTextures();
    }

    CGxDeviceVulkan::DrawState& state = *device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
    // First: opening a command buffer forgets what the last one had.
    const VkCommandBuffer commands = device.m_frames.Commands();
    device.ISyncArea();

    // The client's states are only sent with its own draws.
    if (device.m_appRenderStates[GxRs_ScissorTest].mDirty) {
        state.dirty |= CGxDeviceVulkan::DrawState::DIRTY_SCISSOR;
    }

    const CGxDeviceVulkan::Targets& targets = device.m_targets;
    const VkPipeline pipeline = this->m_pipelines.Get(draw.pipeline,
        { targets.color.image ? targets.color.image->format : VK_FORMAT_UNDEFINED, targets.depth.image ? targets.depth.image->format : VK_FORMAT_UNDEFINED, targets.samples });
    const CGxDeviceVulkan::BufferPlace vertices = device.IBufPlace(draw.vertices);
    const CGxDeviceVulkan::BufferPlace indices = device.IBufPlace(draw.indices);

    if (!pipeline || !vertices.buffer || !indices.buffer) {
        return;
    }

    push.tables.address = this->m_tables.Root();

    if (!push.tables.address) {
        return;
    }

    device.IPassBegin();

    if (!device.m_inPass) {
        return;
    }

    bound.SetPipeline(commands, pipeline);

    // The binding stays at the start of the pool, as for the other draws, which then share it.
    const VkDeviceSize stride = ::Buffer::s_vertexBufDesc[draw.pipeline.vertices].size;
    const VkDeviceSize offset = vertices.offset % stride;

    if (bound.vertexBuffers[0] != vertices.buffer || bound.vertexOffsets[0] != offset || bound.vertexStrides[0] != stride) {
        vkCmdBindVertexBuffers2(commands, 0, 1, &vertices.buffer, &offset, nullptr, &stride);
        bound.vertexBuffers[0] = vertices.buffer;
        bound.vertexOffsets[0] = offset;
        bound.vertexStrides[0] = stride;
    }

    state.BindIndexBuffer(commands, indices.buffer, 0);

    // A new command buffer is told every state once.
    if (!bound.dynamic) {
        device.ISyncDynamicStates(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    }

    device.ISyncViewport(commands);
    bound.SetTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    bound.SetCulling(commands, static_cast<int32_t>(draw.pipeline.culling));
    bound.SetDepth(commands, draw.pipeline.depthTest, draw.pipeline.depthWrite, draw.pipeline.depthFunc);
    bound.SetDepthBias(commands, 0.0f, device.m_vk.m_features.exactDepthBias);
    state.dirty |= CGxDeviceVulkan::DrawState::DIRTY_CULL | CGxDeviceVulkan::DrawState::DIRTY_DEPTH | CGxDeviceVulkan::DrawState::DIRTY_BIAS;

    if (draw.pipeline.blend == GxBlend_ConstantAlpha) {
        bound.SetBlendFactor(commands, draw.blendFactor);
        state.dirty |= CGxDeviceVulkan::DrawState::DIRTY_BLEND_FACTOR;
    }

    if (bound.world.tables.address != push.tables.address || bound.world.view != push.view || bound.world.pass != push.pass) {
        vkCmdPushConstants(commands, device.m_bindless.Layout(), CGxDeviceVulkan::DrawState::PUSH_STAGES, 0, offsetof(WorldPush, spare), &push);
        bound.world = push;
        state.pushMin = 0;
        state.pushMax = sizeof(Push);
    }

    vkCmdDrawIndexed(commands, draw.indexCount, count, static_cast<uint32_t>(indices.offset / sizeof(uint16_t)) + draw.firstIndex, static_cast<int32_t>(vertices.offset / stride) + draw.firstVertex,
        instance);

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, count * (draw.indexCount / 3));
#endif
}
