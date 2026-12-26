#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

namespace GxVk {

/** What a view gives the passes over its screen. It is read during the call alone. */
struct ScreenPassView {
    /// The view, the size of the screen and the light. Of its slots only shadowMaps and shadowSampler are read: the others are given here.
    ModernPrograms::SceneFrame frame;
    ModernPrograms::PassView view;
    /// The maps of the sun in SceneFrame::shadowMaps. Without any the mask carries the occlusion alone.
    ModernPrograms::SunShadows shadows;
    /// The nearest first: past ScreenPasses::MOST_LAMPS they are left out.
    std::span<const ModernPrograms::Lamp> lamps;
    ModernPrograms::OcclusionValues occlusion;
};

/** For the tools: what the passes of the last view were. */
struct ScreenPassCounts {
    uint32_t occlusionDraws = 0;
    uint32_t maskDraws = 0;
    uint32_t lamps = 0;
    /// Of these, drawn again for who carries the others.
    uint32_t bearerLamps = 0;
};

/**
 * The passes over the screen that the programs of the player's files read (modern-programs/Passes.h): the pictures, the programs that
 * draw the occlusion, the mask and the light image, and what these read. The prepass is drawn by others, into the two pictures given here.
 *
 * It takes no memory before the first Prepare that asks for a picture, and gives it back some seconds after the last one. Nothing waits:
 * while a program or a pipeline is on its way Prepare says no, and whoever reads the mask and the light image finds the flat pictures
 * that stand for them. On the main thread.
 */
class ScreenPasses {
    public:
    static constexpr uint32_t MOST_LAMPS = 256;
    /// How long the pictures are kept without a view that asks for them.
    static constexpr std::chrono::seconds KEPT_FOR{ 10 };

    ScreenPasses();
    ~ScreenPasses();
    ScreenPasses(const ScreenPasses&) = delete;
    ScreenPasses& operator=(const ScreenPasses&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();
    /// Once a frame, after its draws: the memory goes some seconds after the last Prepare that asked for a picture.
    void Update(std::chrono::steady_clock::time_point now);

    /// What the device can draw of some settings: a format or a level it has nothing for is replaced by the next one.
    ModernPrograms::PassSettings Possible(ModernPrograms::PassSettings settings) const;

    /**
     * Makes the pictures of these settings for a screen of this size, and asks for the programs. Outside of a pass: a picture that comes or
     * goes waits for the card, which a new size or another setting does and no frame after it.
     *
     * @param samples  of the picture the colours are drawn in: with several the prepass has a depth of its own
     * @return whether a prepass is to be drawn and Draw called after it: all that the settings ask for is ready
     */
    bool Prepare(const ModernPrograms::PassSettings& settings, uint32_t width, uint32_t height, VkSampleCountFlagBits samples);
    /// The last Prepare said yes, in the submission being recorded.
    bool IsReady() const { return this->m_context && this->m_isReady && this->m_preparedIn == this->m_frames->Current(); }

    /// The targets of the prepass, after a Prepare that said yes: the distance along the view and the normals, and the depth it tests
    /// where the colours have none of one sample.
    Image& LinearDepth() { return this->m_pictures[static_cast<size_t>(ModernPrograms::Picture::LinearDepth)].image; }
    Image& Normals() { return this->m_pictures[static_cast<size_t>(ModernPrograms::Picture::Normals)].image; }
    Image* OwnDepth() { return this->m_ownDepth.handle ? &this->m_ownDepth : nullptr; }
    bool HasOwnDepth() const { return this->m_ownDepth.handle != VK_NULL_HANDLE; }
    /// The caller cannot draw the prepass of the last Prepare: there are no passes for the view, and the colours read the flat pictures.
    void Hold();
    /// Around the draws of the prepass: before the first one, whose rendering clears both targets, before each time its rendering is
    /// opened again (again: what it holds is kept), and after the last one.
    void PrepassBecomesTarget(VkCommandBuffer commands, bool again);
    void PrepassBecomesRead(VkCommandBuffer commands);
    /// Around solid things that are drawn after the prepass and write the distance along the view beside their colour: it keeps what it
    /// holds. Outside of a pass.
    void DepthBecomesTarget(VkCommandBuffer commands);
    void DepthBecomesRead(VkCommandBuffer commands);
    /// What the pipelines of the prepass are made for.
    TargetFormats PrepassFormats() const;
    /// What the prepass leaves where nothing is drawn.
    static VkClearColorValue PrepassClear(uint32_t target);

    /**
     * Draws the occlusion, the mask and the light image, once the prepass has ended and outside of a pass. Only the first view of a
     * submission has them. All dynamic states, the pipeline, the first vertex buffer, the second set and the push constants are others
     * afterwards.
     *
     * @return false when nothing was drawn: the pictures hold what the frame before left
     */
    bool Draw(VkCommandBuffer commands, const ScreenPassView& view);

    /// What the colours read: slots that never change, with the flat pictures behind them while there is nothing to show.
    uint32_t MaskSlot() const { return this->m_maskSlot; }
    uint32_t LightSlot() const { return this->m_lightSlot; }
    /// After Draw: the light image for who carries a lamp (Lamp::bearerReach), without that lamp. It holds the part of the screen around
    /// them alone. 0 when no such lamp is in the light image: that one is for all then.
    uint32_t BearerLightSlot() const { return this->m_context && this->m_bearersIn == this->m_frames->Current() ? this->m_bearerSlot : 0; }
    /// The depth along the view the prepass wrote, red, in the units of view space, and a sampler that clamps and takes the nearest
    /// texel. Good to read from the end of the prepass on.
    uint32_t ViewDepthSlot() const { return this->Of(ModernPrograms::Picture::LinearDepth).slot; }
    /// The normals beside it, good to read for as long.
    uint32_t NormalsSlot() const { return this->Of(ModernPrograms::Picture::Normals).slot; }
    uint32_t NearestSampler() const { return this->m_nearestSampler; }
    /// The same for who has slots of its own. Null while the flat picture stands for it.
    VkImageView MaskView() const { return this->m_shownMask; }
    VkImageView LightView() const { return this->m_shownLight; }
    /// Whether the mask that is shown carries the shadow of the sun, and the occlusion.
    const ModernPrograms::PassSettings& Settings() const { return this->m_settings; }

    VkDeviceSize Bytes() const;
#ifdef WOWDECOMP_DEBUG_FEATURES
    /// For the tools: copies a picture over an image of one sample, outside of a pass. Numbers above 1 show as 1.
    void CopyForTools(VkCommandBuffer commands, ModernPrograms::Picture picture, Image& to);
#endif
    const ScreenPassCounts& Counts() const { return this->m_counts; }
    /// Programs and pipelines asked for that are not there yet.
    uint32_t Waiting() const { return this->m_maker.Waiting() + (this->m_isPending ? 1 : 0); }

    private:
    struct PictureState {
        Image image;
        ModernPrograms::PictureDescription description;
        /// Of each level alone, where it has several: targets, and what is read while the next one is written.
        std::vector<VkImageView> levels;
        uint32_t slot = 0;
        std::vector<uint32_t> levelSlots;
    };

    struct Pair {
        ModernPrograms::ProgramPair names;
        FoundPrograms found = { FoundPrograms::State::Later };
    };

    /// A pipeline of a pass, by what it is made for.
    struct Made {
        ModernPrograms::ProgramPair names;
        std::array<VkFormat, 1 + MORE_COLOR_TARGETS> formats = {};
        bool isLamp = false;
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isRefused = false;
    };

    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        uint32_t level = 0;
        uint32_t layer = 0;
    };

    PictureState& Of(ModernPrograms::Picture picture) { return this->m_pictures[static_cast<size_t>(picture)]; }
    const PictureState& Of(ModernPrograms::Picture picture) const { return this->m_pictures[static_cast<size_t>(picture)]; }
    bool MakePictures(uint32_t width, uint32_t height, VkSampleCountFlagBits samples);
    bool MakePicture(PictureState& state, const ModernPrograms::PictureDescription& description);
    void LeavePicture(PictureState& state);
    /// Makes the light image of the bearers like the other one. @return false without memory
    bool MakeBearerLight();
    void LeavePictures();
    bool MakeCommon();
    /// The buffer of the count and the set it is written through. @return false when the card has them and one could not be made
    bool MakeCount();
    /// What the count is to the commands around it.
    enum class CountUse : uint8_t { Read, Cleared, Written };
    void CountBecomes(VkCommandBuffer commands, CountUse from, CountUse to);
    /// Null while it is on its way, and for good once it was refused.
    VkPipeline FindPipeline(const ModernPrograms::ProgramPair& names, std::span<const VkFormat> formats, bool isLamp);
    VkPipeline FindPipeline(const ModernPrograms::OcclusionDraw& draw);
    /// Has the slots the colours read show the pictures, or what stands for them.
    void Show(bool pictures);
    Target TargetOf(const ModernPrograms::PictureTarget& target);
    ModernPrograms::PassSlots Slots() const;
    std::span<uint8_t> WriteRecord(uint32_t number, bool vertex);
    void DrawOver(VkCommandBuffer commands, std::span<const Target> targets, uint32_t width, uint32_t height, VkPipeline pipeline, uint32_t record);
    /// Clears a light image and adds up some of the lamps whose records were written, on a part of it.
    void DrawLamps(VkCommandBuffer commands, const PictureState& state, const Slice& rectangles, std::span<const uint32_t> lamps, const VkRect2D& part);
    /// Fills a picture with one value, for a frame whose pass could not be drawn: what reads it finds nothing of an earlier frame.
    void Fill(VkCommandBuffer commands, ModernPrograms::Picture picture, float value);
    /// The mask without a shadow and the picture of the lamps without a lamp.
    void FillUndrawn(VkCommandBuffer commands, bool mask, bool light);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    GroundPipelines m_maker;
    std::vector<Pair> m_pairs;
    std::vector<Made> m_made;
    bool m_hasPackedLight = false;
    /// The card reads and writes a buffer of whole numbers as the highest level of the occlusion counts with.
    bool m_hasCount = false;
    /// The log has said that it does not.
    mutable bool m_hasSaidNoCount = false;

    ModernPrograms::PassSettings m_settings;
    std::array<PictureState, ModernPrograms::PICTURES> m_pictures;
    /// The light image of the bearers. There is none while no other lamp reaches the part of the screen they are on.
    PictureState m_bearerLight;
    /// What they read in this submission.
    uint32_t m_bearerSlot = 0;
    uint64_t m_bearersIn = 0;
    /// Whether it was drawn since the last Update, and when it was.
    bool m_isBearerLightUsed = false;
    std::chrono::steady_clock::time_point m_bearerLightUsed;
    /// The depth of the prepass where the colours have several samples.
    Image m_ownDepth;
    /// What stands for the maps of the sun where there are none.
    Image m_noMaps;
    uint32_t m_noMapsSlot = 0;
    Buffer m_records;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    /// It names m_records.
    bool m_isSetWritten = false;
    /// What the highest level of the occlusion counts in, read through m_set and written through m_writtenSet.
    Buffer m_count;
    VkBufferView m_countView = VK_NULL_HANDLE;
    VkDescriptorPool m_writtenPool = VK_NULL_HANDLE;
    VkDescriptorSet m_writtenSet = VK_NULL_HANDLE;
    uint32_t m_maskSlot = 0;
    uint32_t m_lightSlot = 0;
    VkImageView m_shownMask = VK_NULL_HANDLE;
    VkImageView m_shownLight = VK_NULL_HANDLE;
    uint32_t m_nearestSampler = 0;
    uint32_t m_linearSampler = 0;
    uint32_t m_mirrorSampler = 0;
    uint32_t m_repeatSampler = 0;

    // Of the last Prepare.
    bool m_isReady = false;
    /// It asked for something that is neither there nor refused.
    bool m_isPending = false;
    uint64_t m_preparedIn = 0;
    std::array<ModernPrograms::OcclusionDraw, ModernPrograms::MAX_OCCLUSION_DRAWS> m_plan;
    std::array<VkPipeline, ModernPrograms::MAX_OCCLUSION_DRAWS> m_planPipelines = {};
    uint32_t m_planned = 0;
    VkPipeline m_maskPipeline = VK_NULL_HANDLE;
    VkPipeline m_lampPipeline = VK_NULL_HANDLE;

    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;
    uint64_t m_drawnIn = 0;
    /// The uploads of this submission have waited for the draws before.
    uint64_t m_rewrittenIn = 0;
    std::optional<std::chrono::steady_clock::time_point> m_lastAsked;
    bool m_asked = false;
    ScreenPassCounts m_counts;
};

} // namespace GxVk
