#pragma once

#include <chrono>
#include "engine/graphics/device/ScreenPassRenderer.h"
#include "engine/graphics/device/vulkan/ScreenPasses.h"

class CGxDeviceVulkan;

/** Draws the passes over the screen (ScreenPasses.h) in the frames of the Vulkan device, with the ground and the buildings it draws. */
class ScreenPassRendererVulkan final : public ScreenPassRenderer {
    public:
    explicit ScreenPassRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_passes.Destroy(); }
    /// Once a frame, after its draws.
    void Update() { this->m_passes.Update(std::chrono::steady_clock::now()); }

    GxVk::ScreenPasses& Passes() { return this->m_passes; }

    bool Prepare(const ModernPrograms::PassSettings& settings) override;
    bool IsReady() const override { return this->m_passes.IsReady(); }
    bool SharesDepth() const override;
    bool HasIntegratedCard() const override;
    bool Begin() override;
    void End(const ScreenPassFrame& frame) override;
    ScreenPassUse Use() const override;
#ifdef WOWDECOMP_DEBUG_FEATURES
    /// For the tools: with WOW_VK_SHOW_PASS set to the number of a picture of the passes, shows it in place of the frame.
    void ShowForTools();
#endif

    private:
    CGxDeviceVulkan& m_device;
    GxVk::ScreenPasses m_passes;
};
