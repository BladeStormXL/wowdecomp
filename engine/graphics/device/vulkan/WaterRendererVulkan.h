#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>
#include "engine/graphics/device/WaterRenderer.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/vulkan/ViewportRect.h"

class CGxDeviceVulkan;

namespace GxVk {

/// A view of the water as the draws of the device have it: the clip space turned over (TurnOver), and the half pixel of the viewport.
inline ModernPrograms::WaterView WaterOnTargets(ModernPrograms::WaterView view) {
    view.clipUpIsPictureTop = false;
    view.viewportShift = ViewportRect::HALF_PIXEL;
    return view;
}

} // namespace GxVk

/**
 * Draws the water in the passes of the Vulkan device, between its other draws.
 *
 * What stays from a submission to the next is the pipelines, the flat pictures and the memory of the copy of the scene and of the records.
 * The blocks are written again for each view, where the card reads them. A copy ends the pass under way, and is made for a view that
 * reads it alone.
 */
class WaterRendererVulkan final : public WaterRenderer {
    public:
    explicit WaterRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}
    ~WaterRendererVulkan() { this->Destroy(); }

    void Create();
    /// The card is done with everything.
    void Destroy();
    /// Once a frame: gives back the memory nothing was drawn with for a while.
    void Update();

    bool HasPrograms() override;
    uint32_t Prepare(const WaterPicture& picture) override;
    bool CanDraw(uint32_t part) const override;
    void CopyScene() override;
    void Draw() override;

    private:
    /// Every pair of programs that is asked for has a pipeline for each kind of target it was drawn into.
    struct Made {
        ModernPrograms::ProgramPair names;
        GxVk::TargetFormats targets;
        GxVk::FoundPrograms found = { GxVk::FoundPrograms::State::Later };
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isRefused = false;
    };

    struct Drawn {
        VkPipeline pipeline = VK_NULL_HANDLE;
        /// 0 for a part that is left to the caller.
        uint32_t record = 0;
        VkBuffer vertices = VK_NULL_HANDLE;
        VkBuffer indices = VK_NULL_HANDLE;
        int32_t firstVertex = 0;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
    };

    VkPipeline FindPipeline(const ModernPrograms::ProgramPair& names, const GxVk::TargetFormats& targets);
    bool MakeFlatPictures();
    bool MakeRecords();
    /// Has the picture of the copy, for the size of the targets or half of it. @return false without one
    bool MakeCopy(bool isHalf);
    void ReleaseCopy();
    /// Whether the colours of the targets of now can be copied.
    bool CanCopy() const;
    /// @return the slot of a picture for a draw recorded now, 0 while it has nothing to show
    uint32_t FindSlot(CGxTex* texture);
    bool Fill(const WaterPicture& picture, const std::array<ModernPrograms::WaterChoice, 2>& choices);

    CGxDeviceVulkan& m_device;
    bool m_created = false;
    /// Its own thread, so that the water does not wait for what the world asks for.
    GxVk::GroundPipelines m_maker;
    std::vector<Made> m_made;
    GxVk::FoundPrograms m_abovePrograms = { GxVk::FoundPrograms::State::Later };

    GxVk::Image m_black;
    GxVk::Image m_far;
    GxVk::Image m_flatWaves;
    uint32_t m_blackSlot = 0;
    uint32_t m_farSlot = 0;
    uint32_t m_flatWavesSlot = 0;

    GxVk::Image m_copy;
    uint32_t m_copySlot = 0;
    /// Those of the pixel stage, then those of the vertex stage.
    GxVk::Buffer m_records;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    /// The records the set names.
    VkBuffer m_setRecords = VK_NULL_HANDLE;

    bool m_isUsed = false;
    bool m_isCopyUsed = false;
    std::optional<std::chrono::steady_clock::time_point> m_unusedSince;
    std::optional<std::chrono::steady_clock::time_point> m_copyUnusedSince;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    uint32_t m_nextRecord = 1;
    bool m_waited = false;
    bool m_needsCopy = false;
    bool m_hasLitFog = false;
    GxVk::TargetFormats m_targets;
    ModernPrograms::SceneFrame m_frame;
    std::vector<Drawn> m_drawn;
};
