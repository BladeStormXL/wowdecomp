#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/LampCells.h"
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/vulkan/SunMaps.h"

namespace GxVk {

/** A list of what the vertices have. Without a buffer all of them have what stands for it. */
struct BuildingStream {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceSize stride = 0;
};

/** What the vertices of the three streams are. */
struct BuildingVertexGpu {
    float position[3];
    float normal[3];
    /// Blue, green, red, alpha, as the next one.
    uint32_t firstColour;
    uint32_t secondColour;
    float coordinates[2][2];
};

static_assert(sizeof(BuildingVertexGpu) == 48);

/** A batch of a building in a picture. What it points to is read by Prepare alone. */
struct BuildingItem {
    /// What it is, for as long as it is shown: the place that is drawn, and the batch. What was written for them is found by these two.
    const void* building = nullptr;
    const void* batch = nullptr;
    /// Of BuildingPicture::places.
    uint32_t place = 0;
    /// With the slots of its pictures.
    const ModernPrograms::BuildingMaterial* material = nullptr;
    const ModernPrograms::BuildingLight* light = nullptr;
    /// All its pictures are there. It is not drawn before, but its programs are asked for.
    bool hasPictures = true;
    /// It is outside: for vertices without first colours.
    bool isOutside = false;
    /// BuildingVertexGpu.
    BuildingStream vertices;
    /// The first colours as the file has them, where those of the vertices were changed.
    BuildingStream firstColours;
    /// BuildingLayersVertex.
    BuildingStream layers;
    /// Of 16 bits.
    VkBuffer indices = VK_NULL_HANDLE;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
};

/** What the buildings of a picture have in common. */
struct BuildingPicture {
    /// The flat pictures in it are given here. In viewToClip up is up.
    ModernPrograms::BuildingFrame frame;
    ModernPrograms::BuildingQuality quality;
    ModernPrograms::BuildingWays ways;
    std::span<const ModernPrograms::BuildingPlacement> places;
    /// The nearest first: past Buildings::MOST_LAMPS they are left out.
    std::span<const ModernPrograms::BuildingLamp> lamps;
    /// Read with BuildingWays::shadowMaps and shadows in the quality.
    SunMapsView sun;
    /// The passes over the screen are drawn for this picture, after a prepass into these targets: the solid batches whose programs of
    /// the prepass are ready are drawn into it by DrawPrepass, and their colours read the mask and the light image of the frame. The others
    /// find their lights as BuildingWays says.
    bool passes = false;
    TargetFormats prepass;
};

/** Why batches of the last picture are not drawn here. */
struct BuildingsLeftOut {
    /// The programs do not draw a shader like theirs.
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
 * What a picture gives all that stands on the ground, as the buildings wrote it for the card: the models read the same memory.
 */
struct SceneOfPicture {
    /// With the flat pictures, the maps of the sun and the projection of this device. Its lists of fogs are empty: they are the caller's.
    ModernPrograms::SceneFrame frame;
    /// As they were used: without room for the maps of the sun there is no shadow.
    ModernPrograms::BuildingQuality quality;
    ModernPrograms::SceneWays ways;
    /// Addresses of blocks. The first is zeros, for the registers a program does not read.
    VkDeviceAddress unread = 0;
    VkDeviceAddress extraLight = 0;
    VkDeviceAddress light = 0;
    VkDeviceAddress projection = 0;
    VkDeviceAddress screen = 0;
    VkDeviceAddress cells = 0;
    VkDeviceAddress shadows = 0;
    /// What bindings Bindless::LAMPS_BINDING and LAMP_CELLS_BINDING of the records set are given.
    VkBuffer lamps = VK_NULL_HANDLE;
    VkBufferView lampCells = VK_NULL_HANDLE;
    /// The submission it is good for, and which of its pictures it is.
    uint64_t submission = 0;
    uint32_t picture = 0;
    /// Changes when the memory of the pictures was given back: `lamps` and `lampCells` of before are gone, whatever their handles.
    uint64_t memory = 0;
    /// The block of the lists without the lamps that have a Lamp::bearerReach, for who carries them, in the same buffer. 0 when there is
    /// no such lamp: `cells` is for all then.
    VkDeviceAddress bearerCells = 0;
};

/**
 * Draws the newer buildings with the programs of the player's files (modern-programs/Building.h).
 *
 * What a batch gives its programs stays on the card, and is written again when something in it changes: a camera that moves writes the
 * blocks of the picture and one for each place. A batch that is not shown for a while gives its room back.
 *
 * A batch that cannot be drawn is left to the caller, one by one, and nothing waits. On the main thread.
 */
class Buildings {
    public:
    /// The most pictures of one submission. Each has blocks of its own, so that a later one writes nothing the draws before it read.
    static constexpr uint32_t MOST_PICTURES = 4;
    /// The most places of one picture, one more for each material whose coordinates are its own there.
    static constexpr uint32_t MOST_PLACES = 2048;
    static constexpr uint32_t MOST_LAMPS = 256;
    /// Submissions after which a batch that was not shown gives its room back.
    static constexpr uint64_t KEPT_FOR = 600;
    /// Submissions after which programs that are missing are asked for again.
    static constexpr uint64_t ASK_EVERY = 600;

    Buildings();
    ~Buildings();
    Buildings(const Buildings&) = delete;
    Buildings& operator=(const Buildings&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();

    /// Whether to call Prepare: not where all programs asked for so far are missing, but for a call now and then.
    bool HasPrograms(uint64_t submission) const { return !this->m_hasNone || submission >= this->m_askedIn + ASK_EVERY; }

    /**
     * Makes a picture ready, in the uploads of the submission: it never ends the pass under way.
     *
     * A picture without an item is made ready too: others read its blocks (Scene).
     *
     * @param targets  what Draw draws to
     * @return how many of the items Draw draws
     */
    uint32_t Prepare(const BuildingPicture& picture, const TargetFormats& targets, std::span<const BuildingItem> items);
    /**
     * Once a frame, after its draws. Batches that are not shown any more give their room back, and all memory goes some seconds after the
     * last picture that had programs, there or on their way: a world without newer buildings keeps none, nor one whose programs are missing.
     */
    void Update(std::chrono::steady_clock::time_point now);
    /// Of the last Prepare, whether Draw draws an item: for the submission it was called in.
    bool CanDraw(uint32_t item) const;

    /**
     * Before the first Draw, and after another draw. The dynamic states are the caller's: triangles, the depth, which is not written by
     * what is blended, and the culling.
     */
    void Begin(VkCommandBuffer commands);
    void Draw(VkCommandBuffer commands, uint32_t item);
    /// Of the last Prepare, whether DrawPrepass draws an item.
    bool IsInPrepass(uint32_t item) const { return this->CanDraw(item) && this->m_drawn[item].prepass; }
    /**
     * Draws an item into the prepass, with the records of its colours. As Draw: after Begin, with the states of its colours and a depth
     * that is written.
     */
    void DrawPrepass(VkCommandBuffer commands, uint32_t item);
    /**
     * Makes the maps of the sun ready for a view whose buildings Prepare was not called for in this submission, for the passes over the
     * screen. After it NeedsSunMaps says whether something is to be drawn.
     */
    void PrepareSunAlone(const SunMapsView& sun);
    /// The maps of the sun are those of a view of the submission being recorded.
    bool HasSunInSubmission() const { return this->m_context && this->m_sunIn == this->m_frames->Current(); }

    const BuildingsLeftOut& LeftOut() const { return this->m_leftOut; }
    /// Of the last Prepare, for the submission it was called in: null when it wrote no picture.
    const SceneOfPicture* Scene() const;
    /// Somebody else draws with the scene of the pictures: Prepare makes one ready in this frame and the next, even when no building is drawn.
    void ShareScene();

    struct Use {
        VkDeviceSize bytes = 0;
        /// Batches that have room on the card.
        uint32_t items = 0;
        uint32_t pipelinesWaiting = 0;
        /// Batches that were written, all together.
        uint64_t written = 0;
    };

    Use InUse() const;

    /// What the last Prepare needs before the first Begin, outside of a pass. Many states are others afterwards (SunMaps::Draw).
    bool NeedsSunMaps() const { return this->m_sunMaps.HasWork(); }
    void DrawSunMaps(VkCommandBuffer commands) { this->m_sunMaps.Draw(commands); }
    const SunMaps& Sun() const { return this->m_sunMaps; }

    private:
    /// All that the blocks of an item are made from, but for the light that follows the camera.
    using Words = std::array<uint32_t, 48>;

    struct Key {
        const void* first = nullptr;
        const void* second = nullptr;
        uint32_t picture = 0;

        bool operator==(const Key&) const = default;
    };

    struct KeyHash {
        using is_avalanching = void;
        uint64_t operator()(const Key& key) const noexcept;
    };

    struct Kept {
        uint32_t number = 0;
        uint64_t shownIn = 0;
        Words words = {};
    };

    struct Place {
        uint32_t number = 0;
        uint64_t shownIn = 0;
        /// The picture of that submission it was written in.
        uint32_t picture = 0;
    };

    struct Pair {
        ModernPrograms::ProgramPair names;
        FoundPrograms found = { FoundPrograms::State::Later };
    };

    /// What a kind of batch is drawn with in this picture.
    struct Choice {
        enum class State : uint8_t { Unasked, Ready, Loading, Refused, OtherShader };

        State state = State::Unasked;
        VkPipeline pipeline = VK_NULL_HANDLE;
        /// Of the prepass, for a batch that is in it.
        VkPipeline prepass = VK_NULL_HANDLE;
    };

    struct PictureMemory {
        /// The blocks of the frame.
        Buffer view;
        Buffer places;
        Buffer lamps;
        Buffer cells;
        VkBufferView cellsView = VK_NULL_HANDLE;
        VkDescriptorSet set = VK_NULL_HANDLE;
        /// Where the lists of the cells may name a lamp.
        LampSlices slices;
        /// The same for the lists of the bearers, which come after the others once there was a bearer.
        LampSlices bearerSlices;
        /// What the records have from the frame, and a number that changes with it.
        std::array<uint32_t, 24> frameWords = {};
        uint32_t frameVersion = 0;
    };

    struct Drawn {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkPipeline prepass = VK_NULL_HANDLE;
        uint32_t number = 0;
        std::array<BuildingStream, 3> streams;
        VkBuffer indices = VK_NULL_HANDLE;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
    };

    struct OldSet {
        uint64_t submission = 0;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    bool MakeCommon();
    bool MakeFlatPictures();
    bool MakePicture(PictureMemory& memory);
    bool ReserveRecords(uint32_t count);
    bool RenewSet(PictureMemory& memory);
    void SetFrame(const BuildingPicture& picture);
    Choice FindChoice(const ModernPrograms::BuildingMaterial& material);
    void LeaveOut(Choice::State state);
    /// @return the number of the place, NONE without room
    uint32_t FindPlace(const BuildingItem& item);
    /// @return the number of the records, 0 without room
    uint32_t FindRecords(const BuildingItem& item, uint32_t place);
    bool WriteItem(const BuildingItem& item, uint32_t number, uint32_t place);
    bool WriteLight(const BuildingItem& item, uint32_t number);
    bool WriteView();
    /// @return false when there is none to read
    bool WriteLamps();
    /// Has room for the lists of the bearers in the cells of a picture.
    bool MakeBearerCells(PictureMemory& memory);
    /// Writes these lists and their block. @return false when all may read the usual ones
    bool WriteBearerLamps(std::span<std::byte> block);
    void Sweep();
    void ReleaseMemory();
    std::span<uint8_t> Write(const Buffer& buffer, VkDeviceSize offset, size_t bytes);
    VkDeviceAddress BlockAddress(uint32_t number) const;
    PipelineDesc Describe(const FoundPrograms& programs, ModernPrograms::BuildingBlend blend) const;
    PipelineDesc DescribePrepass(const FoundPrograms& programs, ModernPrograms::BuildingBlend blend) const;
    Pair& FindPair(const ModernPrograms::ProgramPair& names);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    Pipelines* m_pipelines = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    /// Those of the buildings alone, so that they do not wait for those of the ground.
    GroundPipelines m_maker;
    std::vector<Pair> m_pairs;

    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<OldSet> m_oldSets;
    /// What stands for a list the vertices do not have.
    Buffer m_constants;
    Image m_black;
    Image m_grey;
    Image m_linearGrey;
    Image m_blackVolume;
    uint32_t m_blackSlot = 0;
    uint32_t m_greySlot = 0;
    uint32_t m_linearGreySlot = 0;
    uint32_t m_blackVolumeSlot = 0;

    CardArray m_pixelRecords;
    CardArray m_vertexRecords;
    /// Each with the blocks of PAGE_ITEMS items.
    std::vector<Buffer> m_pages;
    SlotRuns m_numbers;
    ankerl::unordered_dense::map<Key, Kept, KeyHash> m_kept;
    ankerl::unordered_dense::map<Key, Place, KeyHash> m_placeOf;
    SlotRuns m_placeNumbers;
    std::array<PictureMemory, MOST_PICTURES> m_pictures;
    SunMaps m_sunMaps;
    /// The lists of the lamps, before they go to the card.
    std::vector<uint32_t> m_cells;
    /// The same for the bearers, and the lamps in them.
    std::vector<uint32_t> m_bearerCells;
    std::vector<ModernPrograms::BuildingLamp> m_bearerLamps;
    /// The view written last has them.
    bool m_hasBearerCells = false;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    uint32_t m_picture = 0;
    /// The uploads of this submission have waited for the draws before.
    bool m_rewriting = false;
    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;
    uint64_t m_sweptIn = 0;
    /// A picture since the last Update had programs, there or on their way.
    bool m_isUsed = false;
    /// How often the memory of the pictures was given back, from 1.
    uint64_t m_memoryVersion = 1;
    /// The submission ShareScene was last called in, 0 for none.
    uint64_t m_sharedIn = 0;
    /// When Update first saw no such picture, with memory to give back.
    std::optional<std::chrono::steady_clock::time_point> m_unusedSince;
    bool m_hasNone = false;
    /// The last submission Prepare was called in.
    uint64_t m_askedIn = 0;
    ModernPrograms::BuildingFrame m_frame;
    ModernPrograms::BuildingQuality m_quality;
    ModernPrograms::BuildingWays m_ways;
    std::span<const ModernPrograms::BuildingPlacement> m_places;
    std::span<const ModernPrograms::BuildingLamp> m_lamps;
    TargetFormats m_targets;
    bool m_passes = false;
    TargetFormats m_prepassTargets;
    /// The last submission the maps of the sun were made ready in.
    uint64_t m_sunIn = 0;
    std::array<Choice, 256> m_choices;
    std::vector<Drawn> m_drawn;
    BuildingsLeftOut m_leftOut;
    SceneOfPicture m_scene;
    uint64_t m_written = 0;
    /// What Draw bound since Begin.
    Drawn m_bound;
};

} // namespace GxVk
