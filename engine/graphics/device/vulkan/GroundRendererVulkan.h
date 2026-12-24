#pragma once

#include "engine/graphics/device/GroundRenderer.h"
#include "engine/graphics/device/vulkan/Ground.h"

class CGxDeviceVulkan;

/**
 * Draws the ground (Ground.h) in the passes of the Vulkan device, between its other draws. It lives as long as the device object;
 * what it was told of is lost with each device (Generation).
 */
class GroundRendererVulkan final : public GroundRenderer {
    public:
    explicit GroundRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_ground.Destroy(); }

    /// GxVk::Ground::SetPrograms and SetScreenPicture.
    GxVk::Ground& Ground() { return this->m_ground; }

    void SetTextures(FindTexture find) override { this->m_find = find; }
    std::span<uint8_t> Squares(uint32_t count) override { return this->m_ground.Squares(count); }
    void ChunkMade(const GroundChunk& chunk) override { this->m_ground.ChunkMade(chunk); }
    void ChunkGone(uint32_t number) override { this->m_ground.ChunkGone(number); }
    uint32_t Generation() const override { return this->m_ground.Generation(); }
    std::span<const uint32_t> Prepare(const GroundView& view, std::span<const uint32_t> visible) override;
    void Draw() override;

    private:
    GxVk::GroundPicture FindPicture(HTEXTURE texture, bool shown);

    CGxDeviceVulkan& m_device;
    GxVk::Ground m_ground;
    FindTexture m_find = nullptr;
};
