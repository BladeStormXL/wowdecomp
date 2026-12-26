#include "engine/graphics/device/vulkan/EdgeSmoothingRendererVulkan.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

void EdgeSmoothingRendererVulkan::Create() {
    this->m_pass.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

void EdgeSmoothingRendererVulkan::Destroy() {
    this->m_pass.Destroy();
    // The next device may be another card.
    this->m_wantsWritable = false;
    this->m_picture = 0;
}

void EdgeSmoothingRendererVulkan::Update() {
    this->m_pass.Update(std::chrono::steady_clock::now());
}

bool EdgeSmoothingRendererVulkan::IsPossible() {
    const GxVk::Image& picture = this->m_device.m_color;

    if (this->m_picture != picture.number) {
        this->m_picture = picture.number;
        const char* const lacks = picture.samples != VK_SAMPLE_COUNT_1_BIT ? "a picture of one sample a pixel" : this->m_pass.Lacks(picture.format, picture.width, picture.height);
        this->m_isPossible = !lacks;

        if (lacks && lacks != this->m_told) {
            this->m_told = lacks;
            CGxDevice::Log("Vulkan: the edges are not smoothed, for lack of %s", lacks);
        }
    }

    return this->m_isPossible;
}

bool EdgeSmoothingRendererVulkan::Smooth(const ModernPrograms::SmoothingSettings& settings) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;

    if (settings.ffxAntiAliasingMode != ModernPrograms::SMOOTHING_CMAA2) {
        this->m_pass.Leave();
        this->m_wantsWritable = false;
        return false;
    }

    if (!device.m_context || !device.m_color.handle || !device.m_targets.backBuffer || device.m_targets.color.image != &device.m_color) {
        return false;
    }

    const GxVk::Image& picture = device.m_color;

    if (!this->IsPossible()) {
        this->m_pass.Leave();
        this->m_wantsWritable = false;
        return false;
    }

    if (!this->m_pass.HasPipelines(settings, picture.width, picture.height)) {
        return false;
    }

    this->m_wantsWritable = true;

    if (!device.m_isColorWritable || !device.m_world->CanRecord() || !this->m_pass.Prepare(settings, picture)) {
        return false;
    }

    device.IPassEnd();
    this->m_pass.Draw(device.m_frames.Commands(), device.m_color);
    // Its push constants are none of those of the draws.
    device.IStateInvalidate();
    this->m_pictures++;
    return true;
}

EdgeSmoothingUse EdgeSmoothingRendererVulkan::Use() const {
    // Between the pipelines and the first picture the back buffer is made again.
    return { this->m_pass.Bytes(), this->m_pictures, this->m_pass.Waiting() + (this->m_wantsWritable && !this->m_device.m_isColorWritable ? 1 : 0) };
}
