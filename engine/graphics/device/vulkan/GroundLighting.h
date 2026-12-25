#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

/** What a view asks of the light on its ground. */
struct GroundLightingView {
    /// Of the view: WorldTables::Root and the numbers of its records there.
    VkDeviceAddress tables = 0;
    uint32_t view = 0;
    uint32_t light = 0;
    /// GroundViewGpu::shift.
    std::array<float, 3> shift = {};
    /// The light has a ShadowGpu.
    bool hasShadow = false;
    /// It has local lights, and how many of them a chunk receives.
    bool hasLamps = false;
    uint32_t lampsOfChunk = 0;
    /// The size by which the programs of others divide the place of a pixel, and the side of the pictures to it.
    uint32_t width = 0;
    uint32_t height = 0;
    float scale = 1.0f;
    /// In seconds. It may start again.
    double time = 0.0;
};

/** A chunk the view shows. */
struct GroundLightingChunk {
    uint32_t indexCount = 0;
    uint32_t firstIndex = 0;
    int32_t firstVertex = 0;
    /// Of the box around it, relative to the origin of the ground.
    std::array<float, 3> middle = {};
};

/**
 * The shadows on the ground and the light of the lamps on it, drawn into pictures as large as the screen before the colors of a view.
 * The programs of others read both there: they know nothing of the client's shadow maps and of its lamps.
 *
 * Each of the two pictures is there once a view has something to say in it. A view that has nothing for one leaves it as if nothing were
 * there, and once it is so nothing is drawn. After KEPT_SECONDS of such views its memory is given back. Without memory for a picture there
 * is none, and it is asked for again later.
 */
class GroundLighting {
    public:
    enum Picture : uint32_t {
        /// How much of what casts the shadows arrives, in red, and 1 in green.
        Shadow,
        /// The light of the lamps, linear, without the color of the ground.
        Lamps,
    };

    static constexpr uint32_t PICTURES = 2;
    /// How long the memory of a picture is kept without a use. To give it back and to ask for it each time wait for the card, which a player
    /// who walks past one lamp after the other must not notice.
    static constexpr double KEPT_SECONDS = 10.0;

    void Create(Context& context, Frames& frames, Pipelines& programs, GroundPipelines& pipelines, VkPipelineLayout layout);
    /// The device goes away: what was recorded has run.
    void Destroy();
    /// Gives the memory back once the submission being recorded has run.
    void Release();

    /**
     * Makes a view ready. After it the caller has the programs read what View gives, before anything of the submission does.
     * The pictures have the size of the first view of a submission: a later one that is larger reads past their edges.
     *
     * @param chunks  those the view shows, all of them: one without light hides the light behind it. None for a view that needs no pictures
     * @param first   of the submission: only then does a picture get another image
     */
    void Prepare(const GroundLightingView& view, std::span<const GroundLightingChunk> chunks, bool first);
    /// Null while there is no image.
    VkImageView View(Picture picture) const { return this->m_pictures[picture].image.view; }
    /// The last Prepare left something to draw: outside of a pass, before the ground of the view.
    bool HasWork() const { return this->m_hasWork; }
    /**
     * Draws the pictures. All dynamic states, the pipeline, the first vertex buffer, the index buffer and the push constants are others
     * afterwards.
     *
     * @param viewport  of the view, in its target
     */
    void Draw(VkCommandBuffer commands, const VkViewport& viewport, VkBuffer vertices, VkBuffer indices);

    VkDeviceSize Bytes() const;
    /// Times one of the pictures was drawn since the start, and times one was made as if nothing were there.
    uint32_t Drawn() const { return this->m_drawn; }
    uint32_t Cleared() const { return this->m_cleared; }

    private:
    struct State {
        Image image;
        /// The view has something to say in it.
        bool wanted = false;
        /// A view of this submission would have had something to say, but could not get an image any more.
        bool wantedNext = false;
        /// Its pipeline, when the view draws into it.
        VkPipeline pipeline = VK_NULL_HANDLE;
        /// It is as if nothing were there.
        bool flat = false;
        /// Of the last view that had something to say in it.
        double lastWanted = 0.0;
    };

    /// The views until memory that was refused is asked for again.
    static constexpr uint32_t REFUSED_VIEWS = 60;

    VkFormat Format(uint32_t picture) const;
    VkPipeline FindPipeline(uint32_t picture);
    /// Makes the images the view needs, of the size of its pictures, and lets go of those of another size and of those without a use.
    void MakeImages(uint32_t width, uint32_t height, double time);
    void Leave(Image& image);
    void DrawPicture(VkCommandBuffer commands, uint32_t picture, bool clearsDepth, bool keepsDepth);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Pipelines* m_programs = nullptr;
    GroundPipelines* m_pipelines = nullptr;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkFormat m_lampFormat = VK_FORMAT_UNDEFINED;
    std::array<State, PICTURES> m_pictures;
    Image m_depth;
    /// Views to go without asking for memory.
    uint32_t m_refused = 0;

    // Of the last view.
    bool m_hasWork = false;
    GroundLightingPush m_push = {};
    float m_width = 0.0f;
    float m_height = 0.0f;
    uint32_t m_chunks = 0;
    Slice m_commands;

    uint32_t m_drawn = 0;
    uint32_t m_cleared = 0;
};

} // namespace GxVk
