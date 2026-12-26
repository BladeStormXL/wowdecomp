#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/ModelRenderer.h"
#include "engine/graphics/device/vulkan/Buildings.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

namespace GxVk {

/** What the vertices of the models are, in their one stream. */
struct ModelVertexGpu {
    float position[3];
    uint8_t weights[4];
    uint8_t bones[4];
    float normal[3];
    float coordinates[2][2];
};

static_assert(sizeof(ModelVertexGpu) == 48);

/** A draw of a batch of a model, for the copies of a run. What it points to is read by Prepare alone. */
struct ModelItem {
    /// As ModelPart::decal: of its run only the first matrix of the first copy is read.
    const ModernPrograms::DecalShape* decal = nullptr;
    /// In the lists of ModelPass.
    uint32_t run = 0;
    uint32_t material = 0;
    uint32_t state = 0;
    ModernPrograms::ModelVertices vertices = ModernPrograms::ModelVertices::OneBone;
    bool namesBones = false;
    /// All its pictures are there. It is not drawn before, but its programs are asked for.
    bool hasPictures = true;
    /// ModelVertexGpu.
    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VkDeviceSize vertexOffset = 0;
    /// Of 16 bits.
    VkBuffer indices = VK_NULL_HANDLE;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    ModelCover cover = ModelCover::Whole;
    /// As ModelPart::shown.
    float shown = 1.0f;
    /// As ModelPart::bearsLamp.
    bool bearsLamp = false;
};

/** What the models of a pass have in common. */
struct ModelPass {
    /// Of the view the pass is of: null leaves every item out.
    const SceneOfPicture* scene = nullptr;
    /// The fogs of the frame, which the scene does not keep.
    std::span<const ModernPrograms::Fog> fogs;
    std::span<const ModernPrograms::Fog> groupFogs;
    /// With the slots of their pictures.
    std::span<const ModernPrograms::ModelMaterial> materials;
    std::span<const ModernPrograms::ModelState> states;
    std::span<const ModernPrograms::ModelPlacement> places;
    std::span<const C44Matrix* const> bones;
    std::span<const ModelRun> runs;
    /// The view of a sky the items are models of, after SetSky: they then take no fog, and their depth is that of the sky. Null for the world.
    const ModernPrograms::SkyView* sky = nullptr;
    /// The items are drawn into the pass that writes depth and normals before the colours, with the programs the files have for it.
    bool prepass = false;
    /// Blended items fade out where they come near what is behind them, in the picture of viewDepth where it is not 0.
    bool softEdges = false;
    /// SceneFrame::viewDepth and nearestSampler for the pass: 0 for none.
    uint32_t viewDepth = 0;
    uint32_t nearestSampler = 0;
    /// The slot of the normals of the prepass, for a pass of decals alone, which read viewDepth whatever softEdges says. 0: no decal is drawn.
    uint32_t normals = 0;
    /// With prepass: what the colours of the items are drawn into. An item whose colours are not ready stays out. Null leaves all out.
    const TargetFormats* colours = nullptr;
    /// What the items that carry a lamp read as Frame::light0, 0 for the one of the scene.
    uint32_t bearerLight = 0;
};

/** Why items of the last pass are not drawn here. */
struct ModelsLeftOut {
    /// The programs do not draw a batch like theirs.
    uint32_t otherShader = 0;
    /// Their programs or their pipeline are on their way.
    uint32_t loading = 0;
    /// A picture is.
    uint32_t noPictures = 0;
    /// The player has no such programs, or the card or its driver refused them.
    uint32_t refused = 0;
    uint32_t noRoom = 0;
};

/**
 * Draws the newer models with the programs of the player's files (modern-programs/Model.h).
 *
 * What stays from a submission to the next is the pipelines. The blocks and the records of a pass are written again in each: every one
 * of them changes with the camera or with what is in sight. They are in memory that is filled in order, once a submission.
 *
 * The frame, its light, its lamps and the maps of the sun are those the buildings wrote (Buildings::Scene).
 *
 * An item that cannot be drawn is left to the caller, one by one, and nothing waits. On the main thread.
 */
class Models {
    public:
    /// The most items of one pass.
    static constexpr uint32_t MOST_ITEMS = 8192;
    /// Submissions after which programs that are missing are asked for again.
    static constexpr uint64_t ASK_EVERY = 600;

    Models();
    ~Models();
    Models(const Models&) = delete;
    Models& operator=(const Models&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();

    /// Whether to ask at all: not where all programs asked for so far are missing, but now and then.
    bool HasPrograms(uint64_t submission) const { return !this->m_hasNone || submission >= this->m_askedIn + ASK_EVERY; }

    /// What the next pass will ask, when it is known before: the kinds are then judged with it. A pass sets its own.
    void SetQuality(const ModernPrograms::BuildingQuality& quality, const ModernPrograms::SceneWays& ways, bool softEdges);
    /// Whether what is asked and prepared from now on is of the sky, which has less to ask of the programs than the world.
    void SetSky(bool isSky) { this->m_isSky = isSky; }
    /// Gives the memory of the blocks and of the records back once nothing was drawn with it for a while.
    void Update(std::chrono::steady_clock::time_point now);

    /**
     * Whether an item of this kind would be drawn, with the quality that was last set. It asks for what is missing and never waits.
     */
    ModelRenderer::Kind FindKind(const ModernPrograms::ModelMaterial& material, ModernPrograms::ModelVertices vertices, bool namesBones, ModelCover cover, const TargetFormats& targets);

    /// The same for a decal, whole and as it fades.
    ModelRenderer::Kind FindDecalKind(const ModernPrograms::ModelMaterial& material, const TargetFormats& targets);

    /// Asks ahead for what an item of this kind needs to fade (ModelRenderer::AskFaded).
    void AskFaded(const ModernPrograms::ModelMaterial& material, ModernPrograms::ModelVertices vertices, bool namesBones, const TargetFormats& targets);

    /**
     * Makes a pass ready, in the uploads of the submission: it never ends the pass under way.
     *
     * @param targets  what Draw draws to
     * @return how many of the items Draw draws
     */
    uint32_t Prepare(const ModelPass& pass, const TargetFormats& targets, std::span<const ModelItem> items);
    /// Of the last Prepare, whether Draw draws an item: for the submission it was called in.
    bool CanDraw(uint32_t item) const;

    /// Before the first Draw, and after another draw. The dynamic states are the caller's: triangles, the depth and the culling. The blend
    /// constants are set here for a faded item.
    void Begin(VkCommandBuffer commands);
    void Draw(VkCommandBuffer commands, uint32_t item);

    const ModelsLeftOut& LeftOut() const { return this->m_leftOut; }

    struct Use {
        VkDeviceSize bytes = 0;
        /// Written in the last submission that had a pass.
        VkDeviceSize written = 0;
        uint32_t pipelinesWaiting = 0;
        uint32_t kinds = 0;
    };

    Use InUse() const;

    private:
    struct Pair {
        ModernPrograms::ProgramPair names;
        FoundPrograms found = { FoundPrograms::State::Later };
    };

    /// What a kind of batch is drawn with.
    struct Choice {
        enum class State : uint8_t { Unasked, Ready, Loading, Refused, OtherShader };

        State state = State::Unasked;
        bool lightIsOfDraw = false;
        /// False for a ready one as long as something of it is still on its way: the soft edge the hard one stands in for, or the one
        /// that is drawn once there is a depth to fade against, or none any more.
        bool isComplete = false;
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint64_t askedIn = 0;
    };

    struct Drawn {
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint32_t number = 0;
        uint32_t copies = 0;
        VkBuffer vertexBuffer = VK_NULL_HANDLE;
        VkDeviceSize vertexOffset = 0;
        VkBuffer indices = VK_NULL_HANDLE;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
        uint32_t stride = 0;
        /// Below 0 for one that is not faded.
        float shown = -1.0f;
    };

    struct Set {
        /// What it was written with.
        struct Made {
            VkBuffer pixelRecords = VK_NULL_HANDLE;
            VkBuffer vertexRecords = VK_NULL_HANDLE;
            VkBuffer lamps = VK_NULL_HANDLE;
            VkBufferView lampCells = VK_NULL_HANDLE;
            /// SceneOfPicture::memory: a handle may come back for other memory.
            uint64_t memory = 0;

            bool operator==(const Made&) const = default;
        };

        Made made;
        VkDescriptorSet set = VK_NULL_HANDLE;
        uint64_t usedIn = 0;
    };

    /// A part of the memory of the blocks that is being filled.
    struct Segment {
        std::span<uint8_t> memory;
        VkDeviceAddress address = 0;
        size_t used = 0;
    };

    /** What the block of the places of a draw is written from: the copies of a run, and what of a state goes into it. */
    struct PlacesKey {
        std::array<uint32_t, 18> words = {};

        bool operator==(const PlacesKey&) const = default;
    };

    struct PlacesKeyHash {
        using is_avalanching = void;

        uint64_t operator()(const PlacesKey& key) const noexcept { return ankerl::unordered_dense::detail::hash_bytes(key.words.data(), sizeof(key.words)); }
    };

    bool MakeCommon();
    bool MakeFlatPictures();
    void ReleaseMemory();
    /**
     * Looks for the programs of a kind and for their pipeline, and asks for what is missing.
     *
     * @param ahead            as for GroundPipelines::Get
     * @param asksRefused      asks again for programs that were refused
     * @param[out] pipeline    set when the state is Ready
     */
    Choice::State FindPipeline(const ModernPrograms::ModelKind& kind, bool namesBones, ModelCover cover, const TargetFormats& targets, bool ahead, bool asksRefused, VkPipeline& pipeline);
    /**
     * What an item is drawn with. A blended one whose material asks for a soft edge has two pipelines, both asked for: with a hard edge
     * it is drawn while the other is on its way, or refused.
     *
     * @param ahead    as for GroundPipelines::Get
     * @param prepass  with the programs of the pass that writes depth and normals before the colours
     */
    Choice FindChoice(const ModernPrograms::ModelMaterial& material, ModernPrograms::ModelVertices vertices, bool namesBones, ModelCover cover, const TargetFormats& targets, bool ahead = false, bool prepass = false);
    /// The same for a decal.
    Choice FindDecalChoice(const ModernPrograms::ModelMaterial& material, ModelCover cover, const TargetFormats& targets);
    /// The place of targets among those seen, for the key of a choice.
    uint64_t NumberOf(const TargetFormats& targets);
    /// The programs of a pair, asked for when they are missing.
    const FoundPrograms& FindPrograms(const ModernPrograms::ProgramPair& names, bool asksRefused);
    /// One line in the log, for the first kind that these programs do not draw.
    void Say(const ModernPrograms::ModelMaterial& material, const char* why);
    PipelineDesc Describe(const FoundPrograms& programs, const ModernPrograms::ModelKind& kind, bool namesBones, ModelCover cover, const TargetFormats& targets) const;
    /// @return nothing without room
    std::span<std::byte> Allocate(size_t bytes, VkDeviceAddress& address);
    VkDescriptorSet FindSet(const SceneOfPicture& scene);
    /// @return 0 without room
    VkDeviceAddress WritePlaces(const ModelPass& pass, const ModelItem& item);
    bool WriteItem(const ModelPass& pass, const ModelItem& item, const Choice& choice, std::span<std::byte> pixelRecord, std::span<std::byte> vertexRecord);
    bool WriteDecal(const ModelPass& pass, const ModelItem& item, std::span<std::byte> pixelRecord, std::span<std::byte> vertexRecord);
    void WaitOnce();
    /// What the programs are asked for: that of the world, or what of it a sky has.
    ModernPrograms::ModelQuality Quality() const { return this->m_isSky ? ModernPrograms::SkyBoxQuality(this->m_quality) : this->m_quality; }

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    Pipelines* m_pipelines = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    /// Those of the models alone, so that they do not wait for those of the ground and of the buildings.
    GroundPipelines m_maker;
    std::vector<Pair> m_pairs;
    ankerl::unordered_dense::map<uint64_t, Choice> m_choices;
    std::vector<TargetFormats> m_targetsSeen;
    /// The log has its line.
    bool m_said = false;

    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<Set> m_sets;
    /// What stands for what the vertices do not have, and the box of the decals.
    Buffer m_constants;
    Image m_white;
    Image m_greyTwice;
    Image m_linearGreyTwice;
    uint32_t m_whiteSlot = 0;
    uint32_t m_greyTwiceSlot = 0;
    uint32_t m_linearGreyTwiceSlot = 0;

    CardArray m_pixelRecords;
    CardArray m_vertexRecords;
    /// The blocks of a submission, one after the other.
    Buffer m_blocks;
    VkDeviceSize m_blocksUsed = 0;
    Segment m_segment;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    /// The next free record of the submission.
    uint32_t m_nextRecord = 1;
    bool m_waited = false;
    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;
    /// A pass was made ready since the last Update, and since when none was.
    bool m_isUsed = false;
    std::optional<std::chrono::steady_clock::time_point> m_unusedSince;
    bool m_hasNone = false;
    uint64_t m_askedIn = 0;
    VkDeviceSize m_written = 0;
    VkDeviceSize m_writtenBefore = 0;
    ModernPrograms::SceneFrame m_frame;
    /// Of the world: see Quality.
    ModernPrograms::ModelQuality m_quality;
    bool m_isSky = false;
    ModernPrograms::SceneWays m_ways;
    const SceneOfPicture* m_scene = nullptr;
    VkDeviceAddress m_sceneBlock = 0;
    VkDeviceAddress m_projection = 0;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    /// Where what several items share was written: the places by run and by what they take of a state, the material and the edge fade
    /// by material.
    ankerl::unordered_dense::map<PlacesKey, VkDeviceAddress, PlacesKeyHash> m_placesOf;
    std::vector<VkDeviceAddress> m_materialOf;
    std::vector<Drawn> m_drawn;
    ModelsLeftOut m_leftOut;
    /// What Draw bound since Begin.
    Drawn m_bound;
};

} // namespace GxVk
