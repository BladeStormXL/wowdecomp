#include "engine/graphics/device/vulkan/SkyRendererVulkan.h"
#include <algorithm>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

void SkyRendererVulkan::Create() {
    this->m_sky.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

uint32_t SkyRendererVulkan::FindSlot(CGxTex* texture) {
    const CGxDeviceVulkan::Texture* const data = texture ? this->m_device.ITexture(texture) : nullptr;
    return data ? data->slot : 0;
}

bool SkyRendererVulkan::HasPrograms() {
    JOBS_ASSERT_SERIAL();
    return this->m_sky.HasPrograms();
}

bool SkyRendererVulkan::Prepare(const SkyPicture& picture) {
    JOBS_ASSERT_SERIAL();
    WorldRendererVulkan& world = *this->m_device.m_world;

    if (!world.CanRecord()) {
        return false;
    }

    SkyPass pass = { picture, picture.view };
    pass.view.viewToClip = TurnOver(picture.view.viewToClip);
    pass.view.depth = picture.plan.depth;

    for (uint32_t i = 0; i < picture.plan.stepCount; i++) {
        const ModernPrograms::SkyStep& step = picture.plan.steps[i];

        if (step.part == ModernPrograms::SkyPart::Planet) {
            pass.planets[step.index] = this->FindSlot(picture.planets[step.index]);
        } else if (step.part == ModernPrograms::SkyPart::Clouds) {
            pass.clouds = this->FindSlot(picture.clouds);
        }
    }

    this->m_testsDepth = picture.plan.depth == ModernPrograms::SkyDepth::WhereCleared;
    return this->m_sky.Prepare(pass, world.CurrentFormats());
}

void SkyRendererVulkan::Draw(uint32_t step) {
    JOBS_ASSERT_SERIAL();

    if (!this->m_sky.CanDraw(step)) {
        return;
    }

    const VkCommandBuffer commands = this->m_device.m_frames.Commands();
    WorldPipeline states;
    states.culling = 0;
    states.depthTest = this->m_testsDepth;
    states.depthWrite = false;

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return;
    }

    this->m_sky.Draw(commands, step);
    // The next draw of anything else binds its own.
    CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
    bound.pipeline = VK_NULL_HANDLE;
    std::ranges::fill(bound.vertexBuffers, VkBuffer(VK_NULL_HANDLE));
    bound.indexBuffer = VK_NULL_HANDLE;
    bound.world = {};
    state.pushMin = 0;
    state.pushMax = sizeof(Push);

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
#endif
}
