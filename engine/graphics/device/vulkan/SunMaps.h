#pragma once

#include <array>
#include <cstdint>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"

namespace GxVk {

/** The shadow maps of the client for a view, the one with the smallest part of the world first. */
struct SunMapsView {
    static constexpr uint32_t MOST = ModernPrograms::BUILDING_MAX_SHADOW_MAPS;

    /// Of one size and of the depth format of the device. Each is sampled in SHADER_READ_ONLY_OPTIMAL.
    std::array<Image*, MOST> images = {};
    std::array<uint32_t, MOST> slots = {};
    /// As BuildingShadows::Map::toMap.
    std::array<ModernPrograms::Matrix, MOST> toMap;
    uint32_t count = 0;
    /// The first holds what moves alone, and the second what does not.
    bool isFirstForMoving = false;
    /// Each map holds all that casts a shadow in its part of the world: a layer is its map and nothing else.
    bool isWhole = false;
    /// The distance along the view up to which each is read. 0: up to where the map ends in the view.
    std::array<float, MOST> farthest = {};
};

/**
 * The shadow maps of the client as the layers of one picture, for programs that choose the layer by the distance from the eye.
 *
 * The client leaves out of a map what the smaller ones before it hold, since its own programs always read the smallest one there is for a
 * place. Here each layer has what the maps before it hold too, so that every one is whole. Nothing is drawn a second time for that: the
 * maps are copied and put into each other, and only where one of them was drawn since the last time.
 */
class SunMaps {
    public:
    /// The submissions the picture is kept for without a use.
    static constexpr uint64_t KEPT_FOR = 600;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& programs, GroundPipelines& pipelines);
    void Destroy();
    /// Gives the memory back, once the card is done with it. The next Prepare makes it again.
    void Leave();

    /**
     * Makes the picture for a view. A view without maps leaves it, and after a while its memory is given back.
     *
     * @return false without a picture: there is no memory, or nothing asks for it
     */
    bool Prepare(const SunMapsView& view);
    /// The last Prepare left something to draw: outside of a pass, before the view is drawn, and before another Prepare.
    bool HasWork() const { return this->m_hasWork; }
    /// The viewport, the scissor, the states of the depth, the culling, the pipeline and the push constants are others afterwards.
    void Draw(VkCommandBuffer commands);

    /// Of the picture, and the maps in it for the frame. None while the programs that make it are on their way.
    uint32_t Slot() const { return this->m_slot; }
    ModernPrograms::BuildingShadows Shadows(const ModernPrograms::Frame& frame) const;

    VkDeviceSize Bytes() const;
    /// Texels that were copied and drawn since the start.
    uint64_t Texels() const { return this->m_texels; }

    private:
    /// What a layer was made from: the image, and how often it was written then.
    struct Source {
        uint64_t image = 0;
        uint64_t writes = 0;

        bool operator==(const Source&) const = default;
    };

    struct Layer {
        std::array<Source, SunMapsView::MOST> sources;
        /// Where others than its own map are in it.
        VkRect2D others = {};
    };

    /// A layer that is made again, or a part of it.
    struct Work {
        bool wanted = false;
        VkRect2D area = {};
    };

    bool Takes(uint32_t layer, uint32_t map) const;

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    Pipelines* m_programs = nullptr;
    GroundPipelines* m_pipelines = nullptr;
    Image m_picture;
    uint32_t m_slot = 0;
    std::array<Layer, SunMapsView::MOST> m_layers;
    uint64_t m_usedIn = 0;
    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;

    // Of the last Prepare.
    SunMapsView m_view;
    std::array<Work, SunMapsView::MOST> m_work;
    bool m_hasWork = false;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    uint64_t m_texels = 0;
};

} // namespace GxVk
