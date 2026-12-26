#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/FarGroundRenderer.h"
#include "engine/graphics/device/modern-programs/FarGround.h"
#include "engine/graphics/device/vulkan/Ground.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"

namespace GxVk {

/** What a view of the far ground reads beside its tiles: slots. */
struct FarGroundTables {
    /// Those of the near ground, by GroundScreenPicture: both have the same shadows, lamps and fog where they meet.
    std::array<uint32_t, GROUND_SCREEN_PICTURES> screenPictures = {};
    /// One that holds the edge, with the levels of the pictures.
    uint32_t clampSampler = 0;
};

/**
 * The far ground on the card (FarGroundRenderer). A tile has one buffer, with its vertices and its indices, which goes when the tile does and
 * the submissions that read it have run. A view has a place of its own in the memory of the blocks and the records, for one frame.
 */
class FarGround {
    public:
    /// The vertices hold the place alone.
    static constexpr uint32_t VERTEX_BYTES = 12;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs, Ground::FindPicture find, void* param);
    /// What was recorded has been submitted, and has run.
    void Destroy();
    /// Once a frame, after its draws: the views of it are over.
    void Update();

    uint32_t Generation() const { return this->m_generation; }
    FarGroundRenderer::Programs FindPrograms();
    bool TileMade(uint32_t tile, const C3Vector& corner, HTEXTURE colours, HTEXTURE normals, std::span<const C3Vector> places, std::span<const uint16_t> indices);
    void TileGone(uint32_t tile);
    void Clear();
    bool IsReady(uint32_t tile);

    /// Those of the pass before the colours, once it is known. Prepare asks for its pipeline.
    void SetPrepassTargets(const TargetFormats& targets) { this->m_prepassTargets = targets; }
    /// FarGroundRenderer::Prepare. @param targets  those of the colours
    uint32_t Prepare(const GroundView& view, const FarGroundTables& tables, const TargetFormats& targets, std::span<const FarGroundPiece> pieces);
    /**
     * Records the draws of a view. The caller has set the dynamic states but the strides; the pipeline, the first vertex buffer, the index
     * buffer and the push constants are others afterwards.
     *
     * @return the tiles drawn
     */
    uint32_t Draw(VkCommandBuffer commands, uint32_t view);
    /// The same into the targets of the prepass, for a view that has one. IsInPrepass is true from then on.
    uint32_t DrawPrepass(VkCommandBuffer commands, uint32_t view);
    bool IsInPrepass(uint32_t view) const;
    /// The targets a view was made ready for; null for one that is over.
    const TargetFormats* TargetsOf(uint32_t view) const;

    /// Of the card, for the tools.
    uint64_t Bytes() const;

    private:
    /// The views of the frames under way.
    static constexpr uint32_t PLACES = 12;

    struct Picture {
        HTEXTURE texture = nullptr;
        GroundPicture image;
        uint32_t slot = 0;
    };

    struct Tile {
        C3Vector corner = { 0.0f, 0.0f, 0.0f };
        Picture colours;
        Picture normals;
        Buffer buffer;
        VkDeviceSize indexOffset = 0;
        uint32_t indexCount = 0;
    };

    struct Call {
        uint32_t tile = 0;
        /// In the arrays of records: that of the colours. The one of the prepass follows it.
        uint32_t record = 0;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize indexOffset = 0;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
    };

    struct View {
        uint32_t place = 0;
        TargetFormats targets;
        VkPipeline colours = VK_NULL_HANDLE;
        VkPipeline prepass = VK_NULL_HANDLE;
        /// In m_calls. Those of a tile that is gone since draw nothing.
        uint32_t firstCall = 0;
        uint32_t callCount = 0;
        uint32_t tiles = 0;
        bool isInPrepass = false;
    };

    /// After a refusal of the card the next try is about a second later: one that fails is not free.
    static constexpr uint32_t LACK_FRAMES = 60;

    bool MakeMemory();
    std::span<Call> CallsOf(const View& view) { return std::span(this->m_calls).subspan(view.firstCall, view.callCount); }
    bool LookAt(Picture& picture, bool shown);
    void Leave(Tile& tile);
    /// The far ground has no other programs to draw with: one that the driver refuses is the end of it.
    VkPipeline FindPipeline(const FoundPrograms& programs, const TargetFormats& targets);
    bool Write(const ModernPrograms::Frame& frame, uint32_t place, std::span<const Tile* const> tiles);
    uint32_t Record(VkCommandBuffer commands, const View& view, VkPipeline pipeline, uint32_t pass);
    View* Find(uint32_t view);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    std::shared_ptr<TranslatedPrograms> m_translated;
    Ground::FindPicture m_find = nullptr;
    void* m_findParam = nullptr;
    uint32_t m_generation = 0;
    GroundPipelines m_pipelines;
    FoundPrograms m_colours;
    FoundPrograms m_prepass;
    FarGroundRenderer::Programs m_programs = FarGroundRenderer::Programs::Later;
    std::optional<TargetFormats> m_prepassTargets;

    ankerl::unordered_dense::map<uint32_t, Tile> m_tiles;
    /// The blocks of every place, then the records of every place.
    Buffer m_blocks;
    Buffer m_pixelRecords;
    Buffer m_vertexRecords;
    SlotRuns m_places;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    /// Of this frame, by their number less one.
    std::vector<View> m_views;
    /// Of all of them, one view after the other.
    std::vector<Call> m_calls;
    /// Of the view that is being made ready.
    std::vector<const Tile*> m_shown;
    /// The frames left until the memory is asked for again.
    uint32_t m_lacks = 0;
};

} // namespace GxVk
