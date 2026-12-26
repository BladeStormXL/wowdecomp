#include "engine/graphics/device/vulkan/ScreenFogRendererVulkan.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/BuildingRendererVulkan.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

void ScreenFogRendererVulkan::Create() {
    this->m_fog.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

void ScreenFogRendererVulkan::Give(ModernPrograms::SceneFrame& frame, ModernPrograms::BuildingQuality& quality) const {
    if (this->m_fog.IsReady()) {
        frame.frame.fogGrid = this->m_fog.GridSlot();
        frame.fogGridFar = this->m_fog.FarEnd();
        quality.fogGrid = true;
    }
}

bool ScreenFogRendererVulkan::Prepare(const ScreenFogView& view) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;
    return device.m_context && device.m_world->CanRecord() && device.m_screenPasses->Passes().IsReady() && this->m_fog.Prepare(view, device.m_world->CurrentFormats());
}

bool ScreenFogRendererVulkan::Fill() {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;

    if (!this->m_fog.IsReady() || !device.m_world->CanRecord()) {
        return false;
    }

    // The records of the steps and the first set come with the commands of the frame.
    if (device.m_inPass) {
        device.IPassEnd();
    }

    const ScreenPasses& passes = device.m_screenPasses->Passes();
    const bool isFilled = this->m_fog.Fill(device.m_frames.Commands(), passes.IsReady() ? device.m_buildings->Buildings().Scene() : nullptr, passes.ViewDepthSlot(), passes.NearestSampler());
    device.IStateInvalidate();
    return isFilled;
}

void ScreenFogRendererVulkan::Draw() {
    JOBS_ASSERT_SERIAL();

    if (!this->m_fog.CanDraw()) {
        return;
    }

    const VkCommandBuffer commands = this->m_device.m_frames.Commands();
    WorldPipeline states;
    states.culling = 0;
    states.depthTest = false;
    states.depthWrite = false;

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return;
    }

    this->m_fog.Draw(commands);
    this->m_device.IStateInvalidate();

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
#endif
}
