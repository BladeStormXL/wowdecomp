#pragma once

#include <cstdint>
#include <vector>
#include "engine/graphics/device/BendingRenderer.h"
#include "engine/graphics/device/vulkan/BendingPass.h"

class CGxDeviceVulkan;

/** Bends the back buffer of the Vulkan device behind particles (BendingPass.h) in the middle of its frames. */
class BendingRendererVulkan final : public BendingRenderer {
    public:
    explicit BendingRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_pass.Destroy(); }
    /// Once a frame, after its draws.
    void Update();

    State Find(const ModernPrograms::BendSettings& settings) override;
    uint32_t Draw(const BendingView& view) override;
    uint64_t Bytes() const override { return this->m_pass.Bytes(); }

    private:
    /// Whether the back buffer is being drawn into, in a frame that can record.
    bool CanDraw() const;

    CGxDeviceVulkan& m_device;
    GxVk::BendingPass m_pass;
    std::vector<GxVk::BendingDraw> m_draws;
};
