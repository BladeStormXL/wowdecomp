#pragma once

#include <chrono>
#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/vulkan/Buildings.h"

class CGxDeviceVulkan;

/** Draws the newer buildings (Buildings.h) in the passes of the Vulkan device, between its other draws. */
class BuildingRendererVulkan final : public BuildingRenderer {
    public:
    explicit BuildingRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_buildings.Destroy(); }
    /// Once a frame, after its draws.
    void Update() { this->m_buildings.Update(std::chrono::steady_clock::now()); }

    const GxVk::Buildings& Buildings() const { return this->m_buildings; }
    GxVk::Buildings& Buildings() { return this->m_buildings; }
    /// None when one of them has no image.
    GxVk::SunMapsView FindSunMaps(const BuildingSunMaps& sun);
    /// Somebody else draws with the scene of the pictures in this frame.
    void ShareScene() { this->m_buildings.ShareScene(); }

    bool HasPrograms() override;
    uint32_t Prepare(const BuildingView& view) override;
    bool IsCurrent() const override;
    bool CanDraw(uint32_t part) const override { return this->m_buildings.CanDraw(part); }
    void Begin() override { this->m_begins = true; }
    void Draw(uint32_t part) override;
    bool IsInPrepass(uint32_t part) const override { return this->m_buildings.IsInPrepass(part); }
    void DrawPrepass(uint32_t part) override;
    BuildingCounts Counts() const override { return this->m_counts; }

    private:
    /// @return false while one of its pictures is on its way
    bool FindPictures(BuildingViewSurface& surface);
    GxVk::BuildingStream FindStream(CGxBuf* buffer, uint32_t inVertex, uint32_t stride);

    CGxDeviceVulkan& m_device;
    GxVk::Buildings m_buildings;
    bool m_begins = true;
    /// Of the last Prepare: the colours of what was in the prepass test for an equal depth.
    bool m_depthEqual = false;
    /// By part, whether its draw into the prepass was recorded for the picture being drawn.
    std::vector<uint8_t> m_inPrepass;
    void Record(uint32_t part, bool prepass);
    BuildingCounts m_counts;
    /// Those of the last Prepare.
    GxVk::TargetFormats m_targets;
    uint64_t m_submission = 0;
    std::vector<GxVk::BuildingItem> m_items;
    /// Of each part: its culling, and its depth.
    std::vector<WorldPipeline> m_states;
    /// Whether all pictures of a surface are there.
    std::vector<uint8_t> m_hasPictures;
};
