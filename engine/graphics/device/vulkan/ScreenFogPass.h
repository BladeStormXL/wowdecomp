#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include "engine/graphics/device/ScreenFogLevel.h"
#include "engine/graphics/device/ScreenFogRenderer.h"
#include "engine/graphics/device/vulkan/DitherPicture.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

namespace GxVk {

struct SceneOfPicture;

/**
 * Fills the grid of the lit fog of a view and lays it over the screen, with the programs of the player's files
 * (modern-programs/ScreenFog.h).
 *
 * The grid is one picture that all readers of the view share, and with a blend there are two more of its size, which hold what the frame
 * before had. The steps are compute programs, run one after the other: each reads what the one before wrote. What they read beside the
 * grid, the maps of the sun, the lists of the lamps and the depth along the view, is that of the scene the buildings share.
 *
 * On the main thread. Nothing waits: without a program, a pipeline or memory Prepare says no. A new size or number of slices waits for the
 * card once.
 */
class ScreenFogPass {
    public:
    /// The pictures go this long after the last view that asked for them.
    static constexpr std::chrono::seconds KEPT_FOR = std::chrono::seconds(10);

    ScreenFogPass() = default;
    ~ScreenFogPass() { this->Destroy(); }
    ScreenFogPass(const ScreenFogPass&) = delete;
    ScreenFogPass& operator=(const ScreenFogPass&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();
    /// Once a frame, after its draws.
    void Update(std::chrono::steady_clock::time_point now);
    /// Gives the pictures back, once the submissions that read them have run, and forgets what there was no room for.
    void Leave();

    /**
     * @param targets  what Draw draws to
     * @return whether the grid can be read in this submission: a view without a body in it has one of zeros
     */
    bool Prepare(const ScreenFogView& view, const TargetFormats& targets);
    /// The last Prepare said yes, in the submission being recorded.
    bool IsReady() const { return this->m_context && this->m_isReady && this->m_preparedIn == this->m_frames->Current(); }
    /// What Frame::fogGrid and SceneFrame::fogGridFar are for the readers of a view that is ready.
    uint32_t GridSlot() const { return this->m_grid.slot; }
    float FarEnd() const { return this->m_view.values.farEnd; }
    ScreenFogGrid ForReaders() const { return { this->m_grid.slot, this->m_linearClamp, this->m_view.values.farEnd }; }

    /**
     * Outside of a pass, after the maps of the sun, the lists of the lamps and the depth of the view. The compute pipeline, its sets behind
     * the first and the push constants are others afterwards.
     *
     * @param scene      the blocks and the lamps of the view, null when there are none: the grid is then all zeros
     * @param viewDepth  slot of the depth along the view, red
     * @param nearest    slot of a sampler that clamps and takes the nearest texel
     * @return whether the steps were run
     */
    bool Fill(VkCommandBuffer commands, const SceneOfPicture* scene, uint32_t viewDepth, uint32_t nearest);
    /// The last Fill was one of this submission, and filled the grid.
    bool CanDraw() const { return this->IsReady() && this->m_filledIn == this->m_frames->Current(); }
    /**
     * In the pass of the colours. The depth, which is neither tested nor written, and the culling, none, are the caller's. The viewport,
     * the scissor, the pipeline, the second set and the push constants are others afterwards.
     */
    void Draw(VkCommandBuffer commands);

    ScreenFogUse Use() const;

    private:

    struct Grid {
        Image image;
        uint32_t slot = 0;
        /// The set of what a program writes, with this picture in it.
        VkDescriptorSet written = VK_NULL_HANDLE;
    };

    struct Made {
        ModernPrograms::ProgramName name;
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isRefused = false;
    };

    Grid& Of(ModernPrograms::Picture picture);
    /// What the card is without, for the log. Null when it has all.
    const char* Lacks() const;
    bool MakeLayout();
    /// Null while it is on its way, and for good once it was refused.
    VkPipeline FindPipeline(const ModernPrograms::ProgramName& name);
    VkPipeline FindScreenPipeline(const TargetFormats& targets);
    /// @return false when one is missing. m_isRefused says whether it will stay so
    bool FindPipelines(const TargetFormats& targets);
    /// Takes a lower level when there is no room for the pictures that are to be made, and a higher one when there is again and its programs
    /// are there. Until they are the fog stays as it is.
    void ChooseLevel(const TargetFormats& targets);
    ScreenFogMemory Memory() const;
    /// The pictures of these settings are there.
    bool Holds(const ModernPrograms::FogSettings& settings) const;
    /// The plan of the view of m_view with these settings.
    void Plan(const ModernPrograms::FogSettings& settings, uint32_t sunMaps);
    void GiveBack();
    bool MakePictures();
    bool MakePicture(Grid& grid, const ModernPrograms::PictureDescription& description);
    /// Says in the log that there is less than what is asked for, and when that changes.
    void TellLevel();
    void Clear(VkCommandBuffer commands);
    bool FillBlocks(const SceneOfPicture& scene, uint32_t viewDepth, uint32_t nearest);
    void Run(VkCommandBuffer commands, const ModernPrograms::FogGridStep& step, uint32_t record);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    GroundPipelines m_maker;
    std::vector<Made> m_made;
    ModernPrograms::ProgramPair m_screenNames;
    TargetFormats m_screenTargets;
    FoundPrograms m_screenPrograms = { FoundPrograms::State::Later };
    VkPipeline m_screenPipeline = VK_NULL_HANDLE;
    bool m_isScreenRefused = false;
    bool m_isRefused = false;
    bool m_isPending = false;
    /// The log has said what the card is without.
    bool m_isLacking = false;
    bool m_hasLooked = false;

    /// The layout of the steps: the first set is that of all, the second has the records and the lamps, the fourth the picture written.
    VkDescriptorSetLayout m_recordsLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_emptyLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_writtenLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    bool m_isLayoutRefused = false;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    /// One is written each frame: the card is done with that of so many submissions ago.
    std::array<VkDescriptorSet, FRAMES_IN_FLIGHT + 1> m_stepSets = {};
    std::array<VkDescriptorSet, ModernPrograms::FOG_PICTURES> m_writtenSets = {};
    VkDescriptorSet m_screenSet = VK_NULL_HANDLE;

    Grid m_grid;
    std::array<Grid, 2> m_kept;
    std::array<ModernPrograms::PictureDescription, ModernPrograms::FOG_PICTURES> m_descriptions;
    uint32_t m_pictures = 0;
    /// The grid is all zeros.
    bool m_isClear = false;
    DitherPicture m_dither;
    uint32_t m_nearestRepeat = 0;
    uint32_t m_linearClamp = 0;
    Buffer m_records;

    /// Of the last Prepare: its spans are empty, the bodies are in m_bodies.
    ScreenFogView m_view;
    std::vector<ModernPrograms::FogBody> m_bodies;
    ModernPrograms::FogPlan m_plan;
    /// Of the last frame that filled the grid.
    ModernPrograms::FogKept m_keptState;
    bool m_isReady = false;
    uint64_t m_preparedIn = 0;
    uint64_t m_filledIn = 0;
    uint32_t m_stepsRun = 0;

    ScreenFogLevel m_level;
    /// The level the log speaks of, none while it is the one that is asked for.
    std::optional<uint32_t> m_toldLevel;
    bool m_isUsed = false;
    std::optional<std::chrono::steady_clock::time_point> m_lastUsed;
};

} // namespace GxVk
