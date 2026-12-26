#pragma once

#include <cstdint>
#include "engine/graphics/device/EdgeSmoothingRenderer.h"
#include "engine/graphics/device/vulkan/SmoothingPass.h"

class CGxDeviceVulkan;

/** Smooths the edges of the back buffer of the Vulkan device (SmoothingPass.h) in the middle of its frames. */
class EdgeSmoothingRendererVulkan final : public EdgeSmoothingRenderer {
    public:
    explicit EdgeSmoothingRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy();
    /// Once a frame, after its draws.
    void Update();

    /**
     * The back buffer is to be made with SmoothingPass::PICTURE_USAGE: the setting is on, and the programs and the card can do it. It is
     * made again between two frames when this changes, so that a player without the smoothing has the back buffer of before.
     */
    bool WantsWritablePicture() const { return this->m_wantsWritable; }

    bool Smooth(const ModernPrograms::SmoothingSettings& settings) override;
    EdgeSmoothingUse Use() const override;

    private:
    /// Whether the back buffer can be smoothed. The log says once why it cannot.
    bool IsPossible();

    CGxDeviceVulkan& m_device;
    GxVk::SmoothingPass m_pass;
    bool m_wantsWritable = false;
    /// Image::number of the back buffer that was looked at, and what was found.
    uint64_t m_picture = 0;
    bool m_isPossible = false;
    /// What the log was told last.
    const char* m_told = nullptr;
    uint64_t m_pictures = 0;
};
