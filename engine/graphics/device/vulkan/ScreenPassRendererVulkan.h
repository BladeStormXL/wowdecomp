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
    void Update();

    GxVk::ScreenPasses& Passes() { return this->m_passes; }

    /** The picture of the depth of the solid things along the view, for what is drawn after the passes and fades against them. */
    struct ViewDepth {
        /// Slots of the picture, red in the units of view space, and of a sampler that clamps and takes the nearest texel. 0 for
        /// none.
        uint32_t picture = 0;
        uint32_t sampler = 0;
    };

    /**
     * That of the view being drawn, once its prepass is closed: the picture is in the state for reading until the submission ends.
     * None when the view had no passes, when the picture is of another view, or when the player wants no such fade.
     */
    ViewDepth FindViewDepth() const;
    /// The same whether the player wants the fade or not, for what cannot be drawn without: what is laid on the solid things.
    ViewDepth FindSceneDepth() const;
    /// What FindViewDepth will most likely say for the next view of the world: whether the last frame had one. For what is chosen
    /// before the view is opened.
    bool ExpectsViewDepth() const { return this->m_hadViewDepth; }

    bool Prepare(const ModernPrograms::PassSettings& settings) override;
    void BeginView(bool depthFade) override;
    bool ExpectsDepth() const override { return this->m_hadSceneDepth; }
    bool IsReady() const override { return this->m_passes.IsReady(); }
    bool SharesDepth() const override;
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
    /// The submission the prepass of the view being drawn was closed in, 0 for none.
    uint64_t m_viewDepthIn = 0;
    bool m_depthFade = true;
    /// A view of this frame had a picture to fade against, and one of the frame before.
    bool m_hasViewDepth = false;
    bool m_hadViewDepth = false;
    /// The same whether the player wants the fade or not.
    bool m_hasSceneDepth = false;
    bool m_hadSceneDepth = false;
};
