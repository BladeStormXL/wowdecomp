#pragma once

#include "engine/graphics/device/FarGroundRenderer.h"
#include "engine/graphics/device/vulkan/FarGround.h"

class CGxDeviceVulkan;

/**
 * Draws the far ground (FarGround.h) in the passes of the Vulkan device, between its other draws. It lives as long as the device object;
 * what it was told of is lost with each device (Generation).
 */
class FarGroundRendererVulkan final : public FarGroundRenderer {
    public:
    explicit FarGroundRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    void Create();
    void Destroy() { this->m_ground.Destroy(); }
    /// Once a frame.
    void Update();

    void SetTextures(GroundRenderer::FindTexture find) override;
    Programs FindPrograms() override;
    uint32_t Generation() const override { return this->m_ground.Generation(); }
    bool TileMade(uint32_t tile, const C3Vector& corner, HTEXTURE colours, HTEXTURE normals, std::span<const C3Vector> places, std::span<const uint16_t> indices) override;
    void TileGone(uint32_t tile) override;
    void Clear() override;
    bool IsReady(uint32_t tile) override;
    uint32_t Prepare(const GroundView& view, std::span<const FarGroundPiece> pieces) override;
    [[nodiscard]] bool Draw(uint32_t view, bool afterPrepass) override;

    void SetPrepassTargets(const GxVk::TargetFormats& targets) { this->m_ground.SetPrepassTargets(targets); }
    /// Draws the view of the screen into the prepass, which is the pass that is open. @return the tiles drawn
    uint32_t DrawPrepass();

    private:
    GxVk::GroundPicture FindPicture(HTEXTURE texture, bool shown);
    /// After draws of m_ground: nothing the client bound is bound any more. @param drawn  the tiles
    void Forget(uint32_t drawn);

    CGxDeviceVulkan& m_device;
    GxVk::FarGround m_ground;
    GroundRenderer::FindTexture m_find = nullptr;
    /// The view of this frame with passes over the screen, or 0.
    uint32_t m_screenView = 0;
};
