#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/GroundRenderer.h"
#include "engine/graphics/device/vulkan/GroundLighting.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/GroundPrograms.h"
#include "engine/graphics/device/vulkan/WorldPipelines.h"

namespace GxVk {

/** What the programs of a view read beside the ground, as the caller has it for this frame. */
struct GroundTables {
    /// WorldTables::Root.
    VkDeviceAddress tables = 0;
    /// GroundView::view and GroundView::light as the programs know them.
    uint32_t view = 0;
    uint32_t light = 0;
    /// Slots: one that repeats, one that holds the edge.
    uint32_t layerSampler = 0;
    uint32_t clampSampler = 0;
};

/** The image a texture has now. */
struct GroundPicture {
    /// Sampled in SHADER_READ_ONLY_OPTIMAL. Null while there is none.
    VkImageView view = VK_NULL_HANDLE;
    /// Image::number.
    uint64_t number = 0;
};

/** Why chunks of the last view are not drawn here. */
struct GroundLeftOut {
    /// No layer, or more than GROUND_MAX_LAYERS.
    uint32_t noLayers = 0;
    /// A picture is on its way.
    uint32_t loading = 0;
    /// No slots left for its pictures.
    uint32_t noSlots = 0;
    /// No memory when it was made, or a number nobody told of.
    uint32_t noRoom = 0;
    /// Its programs or its pipeline are on their way, or were refused.
    uint32_t noPipeline = 0;
    /// Its kind is not drawn before all the chunks a view shows of it are written, some of them in each submission.
    uint32_t unwritten = 0;
};

/**
 * The ground of the newer maps on the card. For each chunk that has a layer: its vertices, two blocks, two records and its pictures,
 * written when it is made and read by every draw of it since; one indirect call draws all chunks that share a pipeline.
 *
 * A chunk has a place of its own in all these buffers, which it keeps, and which is given again only once the submissions that read it
 * have run. So a new chunk is written while others are drawn. What is written again for a living one, in the uploads of a submission,
 * waits for the draws of the submissions before.
 *
 * It takes no memory before the first chunk.
 */
class Ground {
    public:
    /// @param shown  a view shows the texture, or has lately: said some times a second, for who counts how long a texture has not been
    using FindPicture = GroundPicture (*)(void* param, HTEXTURE texture, bool shown);

    Ground();
    ~Ground();

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, FindPicture find, void* param);
    /// Forgets everything: the device goes away. What was recorded has been submitted.
    void Destroy();
    uint32_t Generation() const { return this->m_generation; }

    /**
     * Has the ground drawn by other programs from the next submission on, and by our own where these have none. Those of before are no
     * longer read once it has begun.
     *
     * A kind of chunk goes to one of the two once it is known whether the others have programs for it: until then its chunks are
     * given back, and also until all those a view shows are written. So a kind never changes from our programs to others.
     *
     * @param programs  null for our own alone
     */
    void SetPrograms(std::shared_ptr<GroundPrograms> programs);
    /**
     * Gives the image behind one of the pictures the screen shares, such as after a new size of the screen. It waits for the card. The
     * shadow mask and the first light are given here, by GroundLighting, once a view has something to say in them.
     *
     * @param view  null for none
     */
    void SetScreenPicture(GroundScreenPicture picture, VkImageView view);
    /// The slot of one, for others that draw ground: the same as long as the device lives. 0 before the first chunk.
    uint32_t ScreenPictureSlot(GroundScreenPicture picture) const { return this->m_recordsPool ? this->m_frame.screenPictures[static_cast<uint32_t>(picture)] : 0; }

    /// GroundRenderer.
    std::span<uint8_t> Squares(uint32_t count);
    void ChunkMade(const GroundChunk& chunk);
    void ChunkGone(uint32_t number);
    void Clear();

    /**
     * Once a frame: gives the memory back when there has been no chunk for a while. A world that is left is most often followed by
     * another one, which would ask for it again.
     */
    void Update(std::chrono::steady_clock::time_point now);

    /// GroundRenderer::Expect.
    void Expect(std::span<const uint32_t> numbers) { this->WantPictures(numbers, false); }

    /**
     * GroundRenderer::Prepare. No pass may be open when HasViewInSubmission.
     *
     * @param targets  those Draw will draw to
     */
    std::span<const uint32_t> Prepare(const GroundView& view, const GroundTables& tables, const TargetFormats& targets, std::span<const uint32_t> visible);
    /// The programs that draw what the last Prepare kept read pictures of the screen that are not drawn yet: DrawLighting comes before Draw.
    bool NeedsLighting() const { return this->m_lighting.HasWork() && this->HasViewInSubmission(); }
    /**
     * Draws these pictures, outside of a pass. All dynamic states, the pipeline, the first vertex buffer, the index buffer and the push
     * constants are others afterwards.
     *
     * @param viewport  the one Draw will have
     */
    void DrawLighting(VkCommandBuffer commands, const VkViewport& viewport);
    /**
     * Records the draws of the last Prepare. The caller has set the dynamic states but the strides; the pipeline, the first vertex
     * buffer, the index buffer and the push constants are others afterwards.
     *
     * @return the chunks drawn: those the last Prepare kept, or none when that was in another submission
     */
    uint32_t Draw(VkCommandBuffer commands);
    /**
     * Asks for the pipeline that writes the depth and the normals of the chunks before their colours, with the programs of others. It
     * never waits.
     *
     * @param targets  of the prepass
     * @return false while there is none: the programs are on their way, or the others have none, or there are no others
     */
    bool PreparePrepass(const TargetFormats& targets);
    /**
     * Records the chunks of the last Prepare that the programs of others draw, into the targets PreparePrepass was asked for. The states and
     * what is bound are as for Draw.
     *
     * @return the chunks drawn
     */
    uint32_t DrawPrepass(VkCommandBuffer commands);
    /// DrawPrepass drew every chunk of the last Prepare, in the submission being recorded: their depth is written.
    bool IsAllInPrepass() const { return this->m_allInPrepassIn == this->m_submission && this->HasViewInSubmission(); }
    /**
     * The mask and the light image of the passes over the screen, which the programs of others read in a view that says so
     * (GroundView::screenPasses) in place of the pictures made here. It may wait for the card.
     *
     * @param mask   null while there is none: the flat picture stands for it, as for the other
     */
    void SetPassPictures(VkImageView mask, VkImageView light);

    /// The chunks the last Prepare kept.
    uint32_t Kept() const { return static_cast<uint32_t>(this->m_visible.size()); }
    /// The last Prepare left something to draw.
    bool HasDraws() const { return !this->m_commands.empty(); }
    /// The submission being recorded already has a view: only for the next one does Prepare need that no pass is open.
    bool HasViewInSubmission() const { return this->m_context && this->m_submission == this->m_frames->Current(); }

    const GroundLeftOut& LeftOut() const { return this->m_leftOut; }

    /// Which programs draw a kind.
    enum class DrawnBy {
        /// None yet: its chunks are given back.
        Nobody,
        Own,
        Others,
    };

    DrawnBy WhoDraws(const GroundKind& kind) const;
    /// GroundRenderer::HasProgramsForStock. The programs are asked for by the first call.
    bool HasOthersForStock();

    /** For the tools. */
    struct Use {
        /// Of the card.
        uint64_t bytes = 0;
        /// Chunks that have a place.
        uint32_t places = 0;
        uint32_t slotsLeft = 0;
        /// Pipelines asked for that are not there yet.
        uint32_t pipelinesWaiting = 0;
        /// Since the start: records written, and origins the ground had.
        uint32_t recordsWritten = 0;
        uint32_t origins = 0;
    };

    Use InUse() const;
    const GroundLighting& Lighting() const { return this->m_lighting; }
    const C3Vector& Origin() const { return this->m_origin; }
    /// For the tests: the vertices of a chunk that has a place, in m_vertices.
    const Buffer& Vertices() const { return this->m_vertices.Memory(); }
    uint32_t FirstVertex(uint32_t number) const;

    private:
    static constexpr uint32_t NONE = UINT32_MAX;
    /// The chunks of a page of blocks: a page stays where it is, since the records have the addresses.
    static constexpr uint32_t PAGE_CHUNKS = 256;
    /// In m_drawers.
    static constexpr uint32_t OWN = 0;
    static constexpr uint32_t OTHERS = 1;

    /** The heights on the border of a chunk, from the west or from the north on. */
    struct Border {
        std::array<float, 9> north = {};
        std::array<float, 9> south = {};
        std::array<float, 9> west = {};
        std::array<float, 9> east = {};
    };

    struct Chunk {
        bool living = false;
        GroundChunkValues values;
        Border border;
        /// GXVK_GROUND_NORTH...: those that lie on the border of a tile.
        uint32_t sides = 0;
        uint32_t place = NONE;
        /// Where its indices are, in lists. Its own list for a chunk with holes.
        uint32_t indexList = 0;
        uint32_t indexCount = 0;
        std::array<uint32_t, 2> squares = {};
        bool hasPictures = false;
        /// A view has shown it: its pictures are looked at from then on.
        bool wanted = false;
        /// In m_pictures: the colors of its layers, then their heights.
        std::array<uint32_t, 2 * GROUND_MAX_LAYERS> pictures = {};
        /// The slots of its run, 0 without one.
        uint32_t runSlots = 0;
        /// m_pictureChanges when its run was made, and when its pictures were last looked at.
        uint64_t runMade = 0;
        uint64_t looked = 0;
        /// m_blockVersion when its blocks were written, 0 for not yet, and the drawer they were written for.
        uint32_t blockVersion = 0;
        /// m_sizeVersion when the block of its layers was written.
        uint32_t sizeVersion = 0;
        uint32_t drawer = OWN;
        /// The submission its moving layers were last written in.
        uint64_t moved = 0;
    };

    /** A texture that layers of living chunks have. */
    struct Picture {
        HTEXTURE texture = nullptr;
        uint32_t users = 0;
        /// A chunk a view has shown has it; one a view has shown since the last look that said so.
        bool wanted = false;
        bool shown = false;
        GroundPicture image;
        /// m_pictureChanges after its last change, 0 before it was looked at.
        uint64_t changed = 0;
    };

    /** Programs, and the blocks they read. */
    struct Drawer {
        /// Null for the others when there are none.
        std::shared_ptr<GroundPrograms> programs;
        GroundPrograms::Sizes sizes;
        /// Its part of the block of the view.
        VkDeviceSize viewOffset = 0;
        /// The two blocks of each chunk it draws, one after the other: made when a view shows a chunk of the page.
        std::vector<Buffer> pages;
    };

    /** What draws the chunks of a kind. */
    struct KindState {
        /// OWN or OTHERS, once it is decided.
        std::optional<uint32_t> drawer;
        const Program* vertex = nullptr;
        const Program* pixel = nullptr;
        /// Its chunks are drawn. Before that no frame reads what is written of them.
        bool open = false;
        /// The kind itself, once the driver has refused a pipeline of the others: ours have it from the next submission on.
        std::optional<GroundKind> refused;
    };

    /** The calls of one pipeline: a command for every place from the first to the last one that is drawn. */
    struct Batch {
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint32_t firstPlace = 0;
        uint32_t firstCommand = 0;
        uint32_t commands = 0;
        /// GroundKind::Number.
        uint32_t kind = 0;
    };

    struct Visible {
        uint32_t number = 0;
        uint32_t kind = 0;
        uint32_t place = 0;
        uint32_t indexList = 0;
        uint32_t indexCount = 0;
    };

    using Heights = std::array<float, GROUND_HEIGHTS>;

    // Made.
    const Chunk* FindNeighbour(const GroundChunk& chunk, int32_t rows, int32_t columns) const;
    /// Gives the border the heights of the living chunks of the same tile that share it.
    Heights Weld(const GroundChunk& chunk) const;
    /// What every chunk needs, when it is not there yet.
    bool Begin();
    bool MakeCommon();
    bool TakePlace(const GroundChunk& chunk, const Heights& heights, Chunk& kept);
    bool ReserveRecords(uint32_t count);
    /// Has the draws read the buffers the records are in now.
    bool RenewRecordsSet();
    void LeaveRecordsSet();
    bool MakeViewBlock();
    bool WriteVertices(const GroundChunk& chunk, const Heights& heights, const Chunk& kept);
    bool WriteIndices(const GroundChunk& chunk, Chunk& kept);
    bool WriteSquares(const GroundChunk& chunk, Chunk& kept);
    uint32_t AddPicture(HTEXTURE texture);
    void RemovePicture(uint32_t index);
    void LeavePlace(Chunk& kept);

    // A view.
    /// Before the pictures are looked at: which of them the view shows. @param first  of the submission
    void WantPictures(std::span<const uint32_t> visible, bool first);
    /// What changes for all chunks, at the first view of a submission: what is recorded in it already keeps what it reads.
    void BeginSubmission(const GroundView& view, const GroundTables& tables);
    /// @param all  otherwise those nobody has looked at yet
    void LookAtPictures(bool all);
    void MoveOrigin(const C3Vector& camera);
    /// To m_origin.
    bool MoveVertices(VkPipeline mover);
    /**
     * Makes a chunk ready to be drawn by a drawer.
     *
     * @param drawn  otherwise it is written ahead, and the size of the target in it may be a former one
     * @return       false when it is not ready, and it is counted in m_leftOut
     */
    bool Refresh(Chunk& chunk, uint32_t drawer, bool drawn);
    /// Writes the size of the target into a chunk that is to be drawn, if it has another one. @return false without memory
    bool RefreshSize(Chunk& chunk);
    bool MakeRun(Chunk& chunk);
    /// @param layersAlone  the first of the two
    bool WriteBlocks(Chunk& chunk, bool layersAlone = false);
    bool WriteRecord(const Chunk& chunk);
    /// @param first  of the submission
    bool WriteView(bool first);
    /// Finds out who draws a kind, if that is known by now.
    void Decide(const GroundKind& kind);
    void GiveToOwn(const GroundKind& kind);
    /// The kinds of the living chunks have to be written before they are drawn again.
    void CloseKinds();
    void SetDrawers();
    /// @param first  of the submission
    VkPipeline FindPipeline(const GroundKind& kind, const TargetFormats& targets, bool first);
    /// @return false without memory for them
    bool MakeCommands(const std::array<VkPipeline, GroundKind::COUNT>& pipelines);
    /// The shadows and the lamps of the view, for the programs of others. @param first  of the submission
    void PrepareLighting(bool first);
    /// Has the slots show the images of m_lighting.
    void ShowLighting();
    /// What the last Prepare kept is not drawn any more.
    void ForgetView();
    /// All that chunks need, once none has a place: what is recorded still reads it.
    void ReleaseMemory();
    /// Before the first write of a view to what draws of earlier submissions read.
    void BeginRewrite();
    /// Of the blocks a chunk has now.
    GroundAddresses Addresses(const Chunk& chunk) const;

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    Pipelines* m_programs = nullptr;
    FindPicture m_find = nullptr;
    void* m_findParam = nullptr;
    uint32_t m_generation = 0;
    /// The limits of the card, once it is known.
    uint32_t m_mostPlaces = 0;

    std::array<Drawer, 2> m_drawers;
    /// The others from the next submission on, when that is to change.
    std::optional<std::shared_ptr<GroundPrograms>> m_nextOthers;
    std::array<KindState, GroundKind::COUNT> m_kinds;
    /// What the chunks of kinds that are not open took in this submission.
    std::chrono::steady_clock::duration m_writing = {};
    GroundPipelines m_pipelines;
    const Program* m_mover = nullptr;
    GroundLighting m_lighting;
    /// Those of m_lighting, or of the passes over the screen, that were given to SetScreenPicture.
    std::array<VkImageView, GroundLighting::PICTURES> m_lightingViews = {};
    /// Those of the passes over the screen, and whether the last view read them.
    std::array<VkImageView, GroundLighting::PICTURES> m_passViews = {};
    bool m_showsPasses = false;
    VkPipeline m_prepassPipeline = VK_NULL_HANDLE;
    /// The submission DrawPrepass drew all the chunks of a view in.
    uint64_t m_allInPrepassIn = 0;
    std::vector<GroundLightingChunk> m_lightingChunks;

    /// By the number of the world.
    std::vector<Chunk> m_chunks;
    /// The living ones by their row and column, for the heights they share.
    ankerl::unordered_dense::map<uint32_t, uint32_t> m_byPlace;
    std::vector<uint8_t> m_squareBytes;

    CardArray m_vertices;
    CardArray m_pixelRecords;
    CardArray m_vertexRecords;
    CardArray m_indices;
    Buffer m_viewBlock;
    GroundSquares m_squares;
    Image m_zeros;
    /// Of the places, from 1 on, and of the lists of chunks with holes.
    SlotRuns m_places;
    SlotRuns m_holeLists;
    uint32_t m_placesUsed = 0;
    /// When Update first saw that no chunk has a place, with memory to give back.
    std::optional<std::chrono::steady_clock::time_point> m_emptySince;
    VkDescriptorPool m_recordsPool = VK_NULL_HANDLE;
    /// Null while the buffers of the records are not both there, or without a set for them: a view asks again.
    VkDescriptorSet m_recordsSet = VK_NULL_HANDLE;

    struct OldSet {
        /// The last one that may read it.
        uint64_t submission = 0;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    std::deque<OldSet> m_oldSets;
    /// The submission in which one of the small things was refused, 0 for none: no other is asked for before the next one.
    uint64_t m_refusedIn = 0;

    std::vector<Picture> m_pictures;
    std::vector<uint32_t> m_freePictures;
    ankerl::unordered_dense::map<HTEXTURE, uint32_t> m_pictureOf;
    uint64_t m_pictureChanges = 0;
    /// Some that are wanted were never looked at.
    bool m_newPictures = false;
    /// When the pictures of all visible chunks were last marked, and whether those of this submission are.
    std::chrono::steady_clock::time_point m_lastShown;
    bool m_marksShown = false;

    /// Those that were given, or null.
    std::array<VkImageView, GROUND_SCREEN_PICTURES> m_screenViews = {};

    /// Of the ground: a corner of the grid of the map. The first chunk that has a place gives the first.
    bool m_hasOrigin = false;
    C3Vector m_origin = { 0.0f, 0.0f, 0.0f };

    // Of the views.
    GroundFrame m_frame;
    GroundPush m_push = {};
    uint32_t m_blockVersion = 1;
    /// The size of the target in the blocks, which a window that is resized or two views in turns change in each frame. It has a
    /// version of its own, so that chunks written ahead stay written.
    uint32_t m_sizeVersion = 1;
    uint32_t m_blockWidth = 0;
    uint32_t m_blockHeight = 0;
    /// The last submission a view was made ready in.
    uint64_t m_submission = 0;
    bool m_rewriting = false;
    /// What the caller asked for: finding a texture may run functions of the game, which may change the caller's own list.
    std::vector<uint32_t> m_asked;
    std::vector<uint32_t> m_left;
    GroundLeftOut m_leftOut;
    std::vector<Visible> m_visible;
    std::vector<VkDrawIndexedIndirectCommand> m_commands;
    /// The commands as the card reads them, good for the submission they were made in.
    Slice m_commandSlice;
    std::vector<Batch> m_batches;
    uint32_t m_recordsWritten = 0;
    uint32_t m_origins = 0;
};

} // namespace GxVk
