#include "engine/graphics/device/vulkan/GroundRendererVulkan.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

void GroundRendererVulkan::Create() {
    this->m_ground.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines,
        [](void* param, HTEXTURE texture, bool shown) { return static_cast<GroundRendererVulkan*>(param)->FindPicture(texture, shown); }, this);
}

GroundPicture GroundRendererVulkan::FindPicture(HTEXTURE texture, bool shown) {
    CGxTex* const gxTexture = this->m_find && texture ? this->m_find(texture) : nullptr;

    // One nobody has seen for a while may lose its first levels when memory is short.
    if (gxTexture && shown) {
        gxTexture->m_lastUsed.store(this->m_device.m_videoMemory.clock, std::memory_order_relaxed);
    }

    const CGxDeviceVulkan::Texture* const data = gxTexture ? this->m_device.ITexture(gxTexture) : nullptr;
    return data ? GroundPicture{ data->image.view, data->image.number } : GroundPicture();
}

std::span<const uint32_t> GroundRendererVulkan::Prepare(const GroundView& view, std::span<const uint32_t> visible) {
    JOBS_ASSERT_SERIAL();
    GroundTables tables;
    TargetFormats targets;
    WorldRendererVulkan& world = *this->m_device.m_world;

    if (world.CanRecord()) {
        // The former view of the same submission has draws in the pass, and shares a block with this one.
        if (this->m_ground.HasViewInSubmission()) {
            this->m_device.IPassEnd();
        }

        tables.view = world.Tables().Resolve(view.view);
        tables.light = world.Tables().Resolve(view.light);
        tables.tables = tables.view ? world.Tables().Root() : 0;
        tables.layerSampler = world.GroundSampler(true);
        tables.clampSampler = world.GroundSampler(false);
        targets = world.CurrentFormats();
    }

    return this->m_ground.Prepare(view, tables, targets, visible);
}

void GroundRendererVulkan::Draw() {
    JOBS_ASSERT_SERIAL();

    if (!this->m_ground.HasDraws()) {
        return;
    }

    // The side the client's own ground shows, and its depth.
    WorldPipeline states;
    states.culling = 1;
    states.depthTest = true;
    states.depthWrite = true;
    states.depthFunc = GxCmp_LEqual;
    const VkCommandBuffer commands = this->m_device.m_frames.Commands();

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return;
    }

    [[maybe_unused]] const uint32_t drawn = this->m_ground.Draw(commands);
    CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
    bound.pipeline = VK_NULL_HANDLE;
    bound.vertexBuffers[0] = VK_NULL_HANDLE;
    bound.indexBuffer = VK_NULL_HANDLE;
    bound.world = {};
    state.pushMin = 0;
    state.pushMax = sizeof(Push);

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, drawn);
#endif
}
