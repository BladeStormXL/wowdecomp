#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "engine/graphics/device/modern-programs/Bending.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

namespace GxVk {

/** The particles of one emitter that bends. */
struct BendingDraw {
    /// In BendingPicture::vertices: whole triangles.
    uint32_t firstVertex = 0;
    uint32_t vertexCount = 0;
    ModernPrograms::BendTexture texture;
};

/** The picture the scene is in, and what it is drawn with. */
struct BendingScene {
    TargetFormats targets;
    uint32_t width = 0;
    uint32_t height = 0;
    /// Of the draws of the scene, with its shift.
    VkViewport viewport = {};
    /// Outside of it nothing changes.
    VkRect2D scissor = {};
};

/** The particles of a view that bend what is behind them. It is read during the call alone. */
struct BendingPicture {
    /// With the clip space of this device, the slots and the samplers. Its picture of the depth is 0 where there is none.
    ModernPrograms::SceneFrame frame;
    BendingScene scene;
    std::span<const ModernPrograms::BendVertex> vertices;
    std::span<const BendingDraw> draws;
};

/** The buffer of the depth the heights are tested against where no program reads the depth. */
struct BendingDepth {
    Image* image = nullptr;
    uint32_t layer = 0;
};

/**
 * The particles that bend what is behind them (modern-programs/Bending.h): the picture of their heights, a copy of the scene, and one draw
 * over the screen. It takes no memory before the first Prepare that has everything else, and none that the card does not have. Nothing
 * waits for a program. On the main thread.
 */
class BendingPass {
    public:
    /// How long the pictures are kept without a particle.
    static constexpr std::chrono::seconds KEPT_FOR{ 10 };
    /// The textures of one view, each way to clamp one counted apart. The emitters of any more are left out.
    static constexpr uint32_t MOST_TEXTURES = 64;

    enum class State : uint8_t {
        Ready,
        /// A program or a pipeline is on its way.
        Loading,
        /// The settings bend nothing, the player has no such programs, or the card refused them.
        Never,
    };

    BendingPass() = default;
    ~BendingPass() { this->Destroy(); }
    BendingPass(const BendingPass&) = delete;
    BendingPass& operator=(const BendingPass&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();
    /// Once a frame, after its draws: the pictures go some seconds after the last Prepare that used them.
    void Update(std::chrono::steady_clock::time_point now);
    /// The pictures go now. The pipelines stay.
    void Leave();

    /// Asks for what bends with these settings in a scene with these targets. No memory is taken.
    State Find(const ModernPrograms::BendSettings& settings, const ModernPrograms::BendHas& has, const TargetFormats& targets);

    /**
     * Makes a view ready.
     *
     * @return whether the three calls below are to follow, in this order and in the same submission
     */
    bool Prepare(const ModernPrograms::BendSettings& settings, const ModernPrograms::BendHas& has, const BendingPicture& picture);
    /// Draws the heights, outside of a pass. The dynamic states, the pipeline and the push constants are others afterwards.
    void DrawHeights(VkCommandBuffer commands, const BendingDepth& depth);
    /**
     * Copies the colours of the scene, outside of a pass.
     *
     * @param source  of the format and the size of the scene, one sample a pixel
     */
    void CopyScene(VkCommandBuffer commands, Image& source, uint32_t layer);
    /// Draws over the scene, in its pass, whose dynamic states are set for a draw without depth and without culling. The viewport and the
    /// scissor are others afterwards.
    void Apply(VkCommandBuffer commands);

    /// Of the pictures.
    uint64_t Bytes() const;
    /// Programs and pipelines asked for that are not there yet.
    uint32_t Waiting() const { return this->m_maker.Waiting() + (this->m_isPending ? 1 : 0); }

    private:
    struct Made {
        ModernPrograms::ProgramPair names;
        TargetFormats targets;
        FoundPrograms found = { FoundPrograms::State::Later };
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isRefused = false;
    };

    /// A picture, with its slot in the shared images.
    struct Picture {
        Image image;
        uint32_t slot = 0;
    };

    struct Drawn {
        uint32_t record = 0;
        uint32_t firstVertex = 0;
        uint32_t vertexCount = 0;
    };

    Made FindPipeline(const ModernPrograms::ProgramPair& names, const TargetFormats& targets, bool isHeights);
    State FindBoth(const ModernPrograms::BendChoice& choice, const TargetFormats& targets, std::array<VkPipeline, 2>& pipelines);
    bool MakeRecords();
    bool MakePictures(const BendingScene& scene);
    void Release(Picture& picture);
    bool Fill(const BendingPicture& picture);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    GroundPipelines m_maker;
    std::vector<Made> m_made;
    bool m_isPending = false;

    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    /// Those of the pixel stage, then those of the vertex stage.
    Buffer m_records;
    Picture m_heights;
    Picture m_copy;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    /// 0 stands for no record.
    uint32_t m_nextRecord = 1;
    bool m_waited = false;
    ModernPrograms::BendChoice m_choice;
    ModernPrograms::BendPicture m_heightsSize;
    BendingScene m_scene;
    /// The pixels of the scene that can change.
    VkRect2D m_box = {};
    /// Of the heights, then of the draw over the screen.
    std::array<VkPipeline, 2> m_pipelines = {};
    Slice m_vertices;
    std::vector<Drawn> m_drawn;
    uint32_t m_applyRecord = 0;

    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;
    /// How many submissions it is not asked for again.
    uint64_t m_refusedFor = 0;
    bool m_isUsed = false;
    std::optional<std::chrono::steady_clock::time_point> m_lastUsed;
};

} // namespace GxVk
