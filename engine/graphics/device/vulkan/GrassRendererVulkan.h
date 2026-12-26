#pragma once

#include <chrono>
#include <cstdint>
#include <vector>
#include "engine/graphics/device/GrassRenderer.h"
#include "engine/graphics/device/vulkan/Grass.h"

class CGxDeviceVulkan;

/** Draws the plants of the ground (Grass.h) in the passes of the Vulkan device, between its other draws. */
class GrassRendererVulkan final : public GrassRenderer {
    public:
    explicit GrassRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_grass.Destroy(); }
    /// Once a frame: gives back the memory nothing was drawn with for a while.
    void Update() { this->m_grass.Update(std::chrono::steady_clock::now()); }

    bool HasPrograms(const ModernPrograms::GrassSettings& settings) override;
    uint64_t Memory() const override { return this->m_grass.MemoryNumber(); }
    uint32_t AddModel(const GrassModel& model) override;
    uint32_t AddChunk(const GrassChunkPlants& chunk) override;
    void RemoveChunk(uint32_t chunk) override;
    bool Prepare(const GrassView& view) override;
    void Draw() override;
    GrassCounts Counts() const override { return this->m_grass.Counts(); }

    private:
    CGxDeviceVulkan& m_device;
    GxVk::Grass m_grass;
    std::vector<uint32_t> m_pictures;
};
