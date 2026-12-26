#pragma once

#include "engine/graphics/device/SkyRenderer.h"
#include "engine/graphics/device/vulkan/Sky.h"

class CGxDeviceVulkan;

/** Draws the sky (Sky.h) in the passes of the Vulkan device, between its other draws. */
class SkyRendererVulkan final : public SkyRenderer {
    public:
    explicit SkyRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_sky.Destroy(); }

    bool HasPrograms() override;
    bool Prepare(const SkyPicture& picture) override;
    void Draw(uint32_t step) override;

    private:
    /// The slot of a texture for a draw recorded now, 0 while it has nothing to show.
    uint32_t FindSlot(CGxTex* texture);

    CGxDeviceVulkan& m_device;
    GxVk::Sky m_sky;
    /// As SkyPlan::depth of the last Prepare.
    bool m_testsDepth = false;
};
