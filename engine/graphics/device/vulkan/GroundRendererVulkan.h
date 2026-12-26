#pragma once

#include <chrono>
#include <memory>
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
    /// Once a frame.
    void Update() { this->m_ground.Update(std::chrono::steady_clock::now()); }

    /// GxVk::Ground::SetPrograms and SetScreenPicture.
    GxVk::Ground& Ground() { return this->m_ground; }

    void SetTextures(FindTexture find) override;
    void UseOwnPrograms(bool own) override;
    bool HasProgramsForStock() override;
    std::span<uint8_t> Squares(uint32_t count) override;
    void ChunkMade(const GroundChunk& chunk) override;
    void ChunkGone(uint32_t number) override;
    void Clear() override;
    uint32_t Generation() const override { return this->m_ground.Generation(); }
    void Expect(std::span<const uint32_t> numbers) override;
    std::span<const uint32_t> Prepare(const GroundView& view, std::span<const uint32_t> visible) override;
    [[nodiscard]] bool Draw(bool afterPrepass = false) override;
    bool CanDraw() const override;
    /**
     * Asks for what draws the chunks into the prepass, for the passes over the screen. @return false while it is not there
     */
    bool PreparePrepass(const GxVk::TargetFormats& targets) { return this->m_ground.PreparePrepass(targets); }
    void SetPassPictures(VkImageView mask, VkImageView light) { this->m_ground.SetPassPictures(mask, light); }
    /// Draws the chunks the last Prepare kept into the prepass, which is the pass that is open. @return those drawn
    uint32_t DrawPrepass();

    private:
    GxVk::GroundPicture FindPicture(HTEXTURE texture, bool shown);

    CGxDeviceVulkan& m_device;
    GxVk::Ground m_ground;
    FindTexture m_find = nullptr;
    /// The programs of the player's files. They live as long as this object: what is translated outlives a lost device.
    std::shared_ptr<GxVk::GroundPrograms> m_players;
    /// UseOwnPrograms.
    bool m_ownAlone = false;
    /// Those of the last Prepare.
    GxVk::TargetFormats m_targets;
};
