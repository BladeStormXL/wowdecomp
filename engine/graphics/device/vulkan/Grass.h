#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "engine/graphics/device/GrassRenderer.h"
#include "engine/graphics/device/vulkan/Buildings.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/world-programs/GrassRecords.h"

namespace GxVk {

/** What a view gives its plants. */
struct GrassPass {
    const GrassView& view;
    /// Of the same view. Null: nothing is drawn.
    const SceneOfPicture* scene = nullptr;
    /// A slot for each picture of the view, 0 for one that is not there.
    std::span<const uint32_t> pictures;
};

/**
 * Draws the plants of the ground with the programs of the player's files (modern-programs/Grass.h).
 *
 * The models, the plants and the ground under them are kept. The plants in sight are chosen by the card (GrassCull.hlsl), and stay chosen as
 * long as nothing of the view changes. The light of the lamps is a picture seen from above, made in two steps, each when what it shows changed.
 * All of that is recorded in the uploads of the submission: no pass under way is broken.
 *
 * Places are relative to an origin that moves with the eye by large steps. On the main thread.
 */
class Grass {
    public:
    /// The most plants and chunks that are kept.
    static constexpr uint32_t MOST_PLANTS = 1u << 21;
    static constexpr uint32_t MOST_CHUNKS = 4096;
    static constexpr uint32_t MOST_MODELS = 1024;

    Grass();
    ~Grass() { this->Destroy(); }
    Grass(const Grass&) = delete;
    Grass& operator=(const Grass&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();
    /// Gives all memory back once nothing was drawn for a while.
    void Update(std::chrono::steady_clock::time_point now);

    // As GrassRenderer has them.

    bool HasPrograms(const ModernPrograms::GrassSettings& settings, const TargetFormats& targets);
    bool IsRefused() const { return this->m_isRefused; }
    uint64_t MemoryNumber() const { return this->m_memory; }
    void Clear();
    uint32_t AddModel(const GrassModel& model);
    uint32_t AddChunk(const GrassChunkPlants& chunk);
    void RemoveChunk(uint32_t chunk);
    bool IsFull() const { return this->m_isFull; }
    /// @param targets  with a second colour target the plants write their distance along the view there, once the pipeline for it is made
    bool Prepare(const GrassPass& pass, const TargetFormats& targets);
    /// Whether the last view is to be drawn with that second target.
    bool WritesDepth() const { return this->m_writesDepth; }
    /// The parts of the last view, in the submission it was made ready in: each is drawn with one culling.
    uint32_t PartCount() const { return this->CanDraw() ? static_cast<uint32_t>(this->m_parts.size()) : 0; }
    bool IsOneSided(uint32_t part) const { return this->m_parts[part].isOneSided; }
    /// The dynamic states are the caller's: triangles, the culling of the part, the depth tested and written.
    void Draw(VkCommandBuffer commands, uint32_t part);
    GrassCounts Counts() const;

    /// Programs and pipelines asked for that are not there yet.
    uint32_t Waiting() const { return this->m_maker.Waiting(); }
    /// For the tests: the draws of the last view, one for each of its models (VkDrawIndexedIndirectCommand), and the plants they draw.
    const Buffer& DrawsOnCard() const { return this->m_draws.Memory(); }
    const Buffer& PlantsOnCard() const { return this->m_drawn.Memory(); }

    private:
    struct Model {
        float reach = 0.0f;
        uint32_t firstVertex = 0;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
        bool isOneSided = false;
    };

    struct Chunk {
        /// 0 for a number nobody has.
        uint32_t firstPlant = 0;
        uint32_t plantCount = 0;
        /// 0 for one without its ground.
        uint32_t ground = 0;
        ModernPrograms::Vector3 corner;
        uint32_t density = 0;
        std::vector<ModernPrograms::GrassRun> runs;
    };

    /// A pair of programs and its pipeline.
    struct Made {
        ModernPrograms::ProgramPair names;
        TargetFormats targets;
        FoundPrograms found = { FoundPrograms::State::Later };
        bool isRefused = false;
    };

    /// The two steps of the picture of the lamps, then the plants.
    enum class Work : uint8_t { LampGround, Lamps, Plants };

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

    /// The plants of a run in a view.
    struct Slice {
        uint32_t first = 0;
        uint32_t count = 0;
        uint32_t chunk = 0;
    };

    /// A part of the draws, whose models agree on the culling.
    struct Part {
        uint32_t first = 0;
        uint32_t count = 0;
        bool isOneSided = false;
    };

    bool CanDraw() const { return this->m_context && this->m_isReady && this->m_submission == this->m_frames->Current(); }
    void WaitOnce();
    bool HasMemory() const;
    /// Answers for a lack of room.
    uint32_t Fill() {
        this->m_isFull = true;
        return GrassRenderer::NONE;
    }
    void ReleaseMemory();
    /// For who goes by the handles of buffers that may be given again: every set is written before it is bound.
    void ForgetSets();
    void ReleasePictures();
    VkPipeline FindPipeline(Work work, const ModernPrograms::ProgramPair& names, const TargetFormats& targets, bool& isRefused);
    /// The words of the second step of the lamps with the two lists where the set of the records has them. Empty while they are on their way.
    std::optional<std::span<const uint32_t>> FindLampWords(const ModernPrograms::ProgramName& name);
    bool FindCullers(std::array<VkPipeline, 4>& cullers);
    bool MakeCommon();
    bool MakePictures(const ModernPrograms::GrassSettings& settings);
    VkDescriptorSet FindSet(const SceneOfPicture& scene);
    void MoveOrigin(const ModernPrograms::Vector3& eye);
    /// Has the card choose the plants of a view. @return false without memory
    bool Choose(const GrassPass& pass, const std::array<VkPipeline, 4>& cullers);
    /// @return false without memory for it
    bool Upload(size_t bytes, std::span<std::byte>& to, VkDeviceAddress& address);
    /// The frame of a scene with the places relative to the origin of the plants, and up in its clip space.
    ModernPrograms::SceneFrame PlacedFrame(const SceneOfPicture& scene) const;
    bool FillRecords(const GrassPass& pass, const ModernPrograms::GrassLampPlan& plan, const ModernPrograms::GrassSlots& slots);
    bool DrawLamps(const GrassPass& pass, const ModernPrograms::GrassLampPlan& plan, const std::array<VkPipeline, 2>& pipelines);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    Pipelines* m_pipelines = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    GroundPipelines m_maker;
    std::vector<Made> m_made;
    std::vector<uint32_t> m_lampWords;
    std::array<const Program*, 4> m_cullers = {};
    /// The ways of the last scene, which the programs are asked for with before there is one.
    ModernPrograms::SceneWays m_ways = { ModernPrograms::LightSource::Cells, true };

    bool m_isRefused = false;
    bool m_isFull = false;
    uint64_t m_memory = 1;
    std::vector<Model> m_models;
    std::vector<Chunk> m_chunks;
    std::vector<uint32_t> m_freeChunks;
    uint32_t m_chunkCount = 0;
    SlotRuns m_plantRuns;
    SlotRuns m_groundRuns;
    CardArray m_plants;
    CardArray m_ground;
    CardArray m_vertices;
    CardArray m_indices;
    uint32_t m_vertexCount = 0;
    uint32_t m_indexCount = 0;
    /// Changes when the ground under the plants does.
    uint64_t m_groundStamp = 1;

    /// What GrassCull.hlsl reads and writes.
    CardArray m_work;
    CardArray m_drawn;
    CardArray m_draws;
    std::vector<std::vector<Slice>> m_slicesOf;
    // Of the view being made, kept for their memory.
    std::vector<GrassChunkGpu> m_chunkRecords;
    std::vector<GrassSliceGpu> m_sliceRecords;
    std::vector<GrassBlockGpu> m_blockRecords;
    std::vector<GrassModelGpu> m_modelRecords;
    std::vector<std::byte> m_nextInput;
    std::vector<std::byte> m_input;
    /// m_drawn holds the plants of m_input.
    bool m_isChosen = false;
    /// The models of the view in the order of the draws, and those of them that agree.
    std::vector<uint32_t> m_modelsDrawn;
    std::vector<Part> m_parts;
    uint32_t m_plantsGiven = 0;

    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<Set> m_sets;
    CardArray m_pixelRecords;
    CardArray m_vertexRecords;
    std::array<Image, ModernPrograms::GRASS_PICTURES> m_pictures;
    std::array<uint32_t, ModernPrograms::GRASS_PICTURES> m_pictureSlots = {};
    Image m_pictureDepth;
    ModernPrograms::GrassLampKept m_lampsKept;
    /// The views until pictures there was no memory for are asked for again.
    uint32_t m_picturesRefused = 0;
    ModernPrograms::Vector3 m_origin;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    bool m_waited = false;
    bool m_isReady = false;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    bool m_writesDepth = false;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    /// Something was drawn since the last Update, and since when nothing was.
    bool m_isUsed = false;
    std::optional<std::chrono::steady_clock::time_point> m_unusedSince;
    /// The same for the picture of the lamps.
    bool m_usesLamps = false;
    std::optional<std::chrono::steady_clock::time_point> m_noLampSince;
    GrassCounts m_counts;
};

} // namespace GxVk
