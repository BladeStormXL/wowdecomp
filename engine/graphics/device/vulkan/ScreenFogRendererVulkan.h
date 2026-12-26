#pragma once

#include <chrono>
#include "engine/graphics/device/ScreenFogRenderer.h"
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/vulkan/ScreenFogPass.h"

class CGxDeviceVulkan;

/**
 * Draws the lit fog (ScreenFogPass.h) in the frames of the Vulkan device: with the blocks the buildings of the view share, and the depth of
 * the prepass of its passes over the screen. A view without these passes has no fog.
 */
class ScreenFogRendererVulkan final : public ScreenFogRenderer {
    public:
    explicit ScreenFogRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_fog.Destroy(); }
    /// Once a frame, after its draws.
    void Update() { this->m_fog.Update(std::chrono::steady_clock::now()); }
    /// Gives a view the grid its blended things read, when it has one.
    void Give(ModernPrograms::SceneFrame& frame, ModernPrograms::BuildingQuality& quality) const;

    bool Prepare(const ScreenFogView& view) override;
    bool Fill() override;
    void Draw() override;
    ScreenFogGrid Grid() const override { return this->m_fog.CanDraw() ? this->m_fog.ForReaders() : ScreenFogGrid(); }
    void Leave() override { this->m_fog.Leave(); }
    ScreenFogUse Use() const override { return this->m_fog.Use(); }

    private:
    CGxDeviceVulkan& m_device;
    GxVk::ScreenFogPass m_fog;
};
