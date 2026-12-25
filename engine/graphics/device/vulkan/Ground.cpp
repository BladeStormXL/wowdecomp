#include "engine/graphics/device/vulkan/Ground.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <Shaders/GroundMove.h>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/modern-programs/Passes.h"

namespace GxVk {

namespace {

constexpr uint32_t CELLS = 8;
constexpr uint32_t CELL_INDICES = 4 * 3;
/// Two triangles for each cell along a side.
constexpr uint32_t WALL_INDICES = CELLS * 2 * 3;
/// What a list has room for: all cells and the walls of two sides.
constexpr uint32_t LIST_INDICES = CELLS * CELLS * CELL_INDICES + 2 * WALL_INDICES;
/// How far a wall goes down: what the heights of two tiles can differ by is far less.
constexpr float WALL_HEIGHT = 0.05f;

/// How far the camera goes from the origin of the ground before that follows: the side of a tile. Up to there a float is exact to
/// some hundred thousandths of a yard.
constexpr float ORIGIN_REACH = 533.33333f;

constexpr VkDeviceSize BLOCK_ALIGNMENT = 64;

/// The time of the main thread that writing the chunks of a kind nobody sees yet may take in a submission: thousands of them take some
/// milliseconds together. At least one chunk is written.
constexpr std::chrono::microseconds MOST_WRITING(250);

/// The most chunks that have a place at a time: a view shows some thousands.
constexpr uint32_t MOST_PLACES = 65536;

/// The sides whose lists all chunks without holes share, by the number of the list.
constexpr uint32_t SHARED_LISTS[] = { 0, GXVK_GROUND_NORTH, GXVK_GROUND_SOUTH, GXVK_GROUND_WEST, GXVK_GROUND_EAST, GXVK_GROUND_NORTH | GXVK_GROUND_WEST,
    GXVK_GROUND_NORTH | GXVK_GROUND_EAST, GXVK_GROUND_SOUTH | GXVK_GROUND_WEST, GXVK_GROUND_SOUTH | GXVK_GROUND_EAST };
constexpr uint32_t SHARED_LIST_COUNT = std::size(SHARED_LISTS);

/// Where the line between two rows, or two columns, of chunks lies: as the files of the maps have it.
float Line(uint32_t number) {
    return 17066.666f - static_cast<float>(number) * GXVK_GROUND_CHUNK_SIDE;
}

/// The lines of a chunk relative to the origin, from corner to centre to corner, in one direction. GroundMove.hlsl makes the same.
std::array<float, 17> Lines(uint32_t number, float origin) {
    const float first = Line(number) - origin;
    std::array<float, 17> lines;

    for (uint32_t i = 0; i < 16; i++) {
        const float away = static_cast<float>(i) * GXVK_GROUND_HALF_CELL;
        lines[i] = first - away;
    }

    // That of the next chunk, to the bit.
    lines[16] = Line(number + 1) - origin;
    return lines;
}

/// The vertices of a side, in the order of the walls: from the west, or from the north.
uint32_t EdgeVertex(uint32_t side, uint32_t along) {
    switch (side) {
        case GXVK_GROUND_NORTH:
            return along;
        case GXVK_GROUND_SOUTH:
            return CELLS * GXVK_GROUND_VERTEX_STRIDE + along;
        case GXVK_GROUND_WEST:
            return along * GXVK_GROUND_VERTEX_STRIDE;
        default:
            return along * GXVK_GROUND_VERTEX_STRIDE + CELLS;
    }
}

/// The sides of a chunk that are the border of its tile.
uint32_t TileSides(uint32_t row, uint32_t column) {
    constexpr uint32_t LAST = GROUND_CHUNKS_PER_TILE_SIDE - 1;
    const uint32_t rowInTile = row % GROUND_CHUNKS_PER_TILE_SIDE;
    const uint32_t columnInTile = column % GROUND_CHUNKS_PER_TILE_SIDE;
    return (rowInTile == 0 ? GXVK_GROUND_NORTH : 0) | (rowInTile == LAST ? GXVK_GROUND_SOUTH : 0) | (columnInTile == 0 ? GXVK_GROUND_WEST : 0)
        | (columnInTile == LAST ? GXVK_GROUND_EAST : 0);
}

bool IsHole(uint64_t holes, uint32_t row, uint32_t column) {
    return holes >> (row * CELLS + column) & 1;
}

/**
 * The triangles of a chunk: four a cell, around its centre, then the walls of its sides.
 *
 * @return how many indices there are in `list`
 */
uint32_t MakeIndices(uint64_t holes, uint32_t sides, std::array<uint16_t, LIST_INDICES>& list) {
    uint32_t count = 0;
    const auto add = [&list, &count](uint32_t a, uint32_t b, uint32_t c) {
        for (uint32_t vertex : { a, b, c }) {
            list[count++] = static_cast<uint16_t>(vertex);
        }
    };

    for (uint32_t row = 0; row < CELLS; row++) {
        for (uint32_t column = 0; column < CELLS; column++) {
            if (IsHole(holes, row, column)) {
                continue;
            }

            const uint32_t northWest = row * GXVK_GROUND_VERTEX_STRIDE + column;
            const uint32_t northEast = northWest + 1;
            const uint32_t centre = northWest + CELLS + 1;
            const uint32_t southWest = northWest + GXVK_GROUND_VERTEX_STRIDE;
            const uint32_t southEast = southWest + 1;
            add(centre, northWest, southWest);
            add(centre, northEast, northWest);
            add(centre, southEast, northEast);
            add(centre, southWest, southEast);
        }
    }

    uint32_t foot = GXVK_GROUND_VERTICES;

    for (uint32_t side : { GXVK_GROUND_NORTH, GXVK_GROUND_SOUTH, GXVK_GROUND_WEST, GXVK_GROUND_EAST }) {
        if (!(sides & side)) {
            continue;
        }

        const bool alongRow = side & (GXVK_GROUND_NORTH | GXVK_GROUND_SOUTH);
        const uint32_t across = side & (GXVK_GROUND_SOUTH | GXVK_GROUND_EAST) ? CELLS - 1 : 0;
        // Its front is outside.
        const bool forward = side & (GXVK_GROUND_NORTH | GXVK_GROUND_EAST);

        for (uint32_t i = 0; i < CELLS; i++) {
            if (alongRow ? IsHole(holes, across, i) : IsHole(holes, i, across)) {
                continue;
            }

            const uint32_t from = forward ? i : i + 1;
            const uint32_t to = forward ? i + 1 : i;
            add(EdgeVertex(side, from), EdgeVertex(side, to), foot + from);
            add(EdgeVertex(side, to), foot + to, foot + from);
        }

        foot += GXVK_GROUND_SIDE_VERTICES;
    }

    return count;
}

uint32_t PackNormal(const int8_t* normal) {
    return static_cast<uint8_t>(normal[0]) | static_cast<uint8_t>(normal[1]) << 8 | static_cast<uint8_t>(normal[2]) << 16;
}

/// The view from a place, both in the space of the ground: a point times the matrix is (point - place) turned.
GroundMatrix LookFrom(const GroundMatrix& turn, const C3Vector& place) {
    GroundMatrix look = turn;

    for (uint32_t i = 0; i < 3; i++) {
        look.m[12 + i] = -(place.x * turn.m[i] + place.y * turn.m[4 + i] + place.z * turn.m[8 + i]);
        look.m[i * 4 + 3] = 0.0f;
    }

    look.m[15] = 1.0f;
    return look;
}

/// Of the world's grid, as a key.
uint32_t PlaceKey(uint32_t row, uint32_t column) {
    return row * GROUND_CHUNKS_PER_MAP_SIDE + column;
}

bool IsWhole(const GroundChunk& chunk) {
    const size_t squares = chunk.layers.empty() ? 0 : chunk.layers.size() - 1;
    return chunk.row < GROUND_CHUNKS_PER_MAP_SIDE && chunk.column < GROUND_CHUNKS_PER_MAP_SIDE && chunk.heights.size() >= GROUND_HEIGHTS
        && chunk.normals.size() >= GROUND_HEIGHTS * 3 && (chunk.colors.empty() || chunk.colors.size() >= GROUND_HEIGHTS)
        && chunk.weights.size() >= squares * GROUND_SQUARE_BYTES && (chunk.bakedShadow.empty() || chunk.bakedShadow.size() >= GROUND_SQUARE_BYTES);
}

/// Has everything after it wait for what was written before it.
void ShowWrites(VkCommandBuffer commands, VkPipelineStageFlags2 stages, VkAccessFlags2 writes) {
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = stages;
    barrier.srcAccessMask = writes;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

VkDeviceSize AlignBlock(VkDeviceSize bytes) {
    return (bytes + BLOCK_ALIGNMENT - 1) & ~(BLOCK_ALIGNMENT - 1);
}

} // namespace

Ground::Ground()
    : m_vertices(GXVK_GROUND_VERTEX_ROOM * sizeof(GroundVertexGpu), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Ground vertices"),
      m_pixelRecords(GXVK_RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Ground pixel records"),
      m_vertexRecords(GXVK_RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Ground vertex records"),
      m_indices(LIST_INDICES * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, "Ground indices") {}

Ground::~Ground() {
    this->Destroy();
}

void Ground::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, FindPicture find, void* param) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = &pipelines;
    this->m_find = find;
    this->m_findParam = param;
    this->m_generation++;

    const VkPhysicalDeviceLimits& limits = context.m_properties.limits;
    const VkDeviceSize most = std::min({ static_cast<VkDeviceSize>(MOST_PLACES), static_cast<VkDeviceSize>(limits.maxStorageBufferRange / GXVK_RECORD_BYTES),
        context.m_maxBufferBytes / (GXVK_GROUND_VERTEX_ROOM * sizeof(GroundVertexGpu)), static_cast<VkDeviceSize>(limits.maxComputeWorkGroupCount[1]),
        static_cast<VkDeviceSize>(GXVK_TABLE_ROWS / GXVK_GROUND_VERTEX_ROOM), static_cast<VkDeviceSize>(GXVK_TABLE_RECORDS) });
    this->m_mostPlaces = static_cast<uint32_t>(most);
    this->m_places.Create(1, this->m_mostPlaces);
    this->m_holeLists.Create(SHARED_LIST_COUNT, this->m_mostPlaces);
    this->m_pipelines.Create(pipelines);
    this->m_lighting.Create(context, frames, pipelines, this->m_pipelines, bindless.Layout());
    this->m_squares.Create(context, frames);

    this->SetDrawers();
}

void Ground::SetDrawers() {
    if (!this->m_drawers[OWN].programs) {
        this->m_drawers[OWN].programs = MakeOwnGroundPrograms();
    }

    if (this->m_nextOthers) {
        this->m_drawers[OTHERS].programs = std::move(*this->m_nextOthers);
        this->m_nextOthers.reset();
    }

    VkDeviceSize offset = 0;

    for (Drawer& drawer : this->m_drawers) {
        drawer.sizes = drawer.programs ? drawer.programs->BlockSizes() : GroundPrograms::Sizes();
        drawer.viewOffset = offset;
        offset += AlignBlock(drawer.sizes.view);
    }

    this->m_kinds = {};
}

void Ground::Destroy() {
    if (!this->m_context) {
        return;
    }

    vkDeviceWaitIdle(this->m_context->m_device);

    // The slots outlive the ground: it may be made again with the same device.
    for (const Chunk& chunk : this->m_chunks) {
        if (chunk.runSlots) {
            this->m_bindless->RemoveRun(chunk.values.pictures, chunk.runSlots);
        }
    }

    for (uint32_t slot : this->m_frame.screenPictures) {
        this->m_bindless->RemoveImage(slot);
    }

    this->m_lighting.Destroy();
    this->m_lightingViews = {};
    this->m_passViews = {};
    this->m_showsPasses = false;
    this->m_prepassPipeline = VK_NULL_HANDLE;
    this->m_allInPrepassIn = 0;
    this->m_pipelines.Destroy();
    this->m_squares.Destroy();

    for (CardArray* array : { &this->m_vertices, &this->m_pixelRecords, &this->m_vertexRecords, &this->m_indices }) {
        array->Destroy(*this->m_context);
    }

    for (Drawer& drawer : this->m_drawers) {
        for (Buffer& page : drawer.pages) {
            this->m_context->DestroyBuffer(page);
        }

        drawer.pages.clear();
    }

    this->m_context->DestroyBuffer(this->m_viewBlock);
    this->m_context->DestroyImage(this->m_zeros);

    if (this->m_recordsPool) {
        vkDestroyDescriptorPool(this->m_context->m_device, this->m_recordsPool, nullptr);
    }

    this->m_recordsPool = VK_NULL_HANDLE;
    this->m_recordsSet = VK_NULL_HANDLE;
    this->m_oldSets.clear();
    this->m_chunks.clear();
    this->m_byPlace.clear();
    this->m_pictures.clear();
    this->m_freePictures.clear();
    this->m_pictureOf.clear();
    this->m_newPictures = false;
    this->m_kinds = {};
    this->m_mover = nullptr;
    // The images behind them belong to the device that goes.
    this->m_screenViews = {};
    this->m_frame = {};
    this->m_placesUsed = 0;
    this->m_hasOrigin = false;
    this->m_submission = 0;
    this->m_refusedIn = 0;
    this->m_emptySince.reset();
    this->ForgetView();
    this->m_context = nullptr;
    this->m_generation++;
}

void Ground::Clear() {
    for (Chunk& chunk : this->m_chunks) {
        this->LeavePlace(chunk);
    }

    this->m_chunks.clear();
    this->m_byPlace.clear();
    this->m_pictures.clear();
    this->m_freePictures.clear();
    this->m_pictureOf.clear();
    this->m_newPictures = false;

    if (this->m_context) {
        this->ReleaseMemory();
    }
}

void Ground::ReleaseMemory() {
    this->ForgetView();

    for (CardArray* array : { &this->m_vertices, &this->m_pixelRecords, &this->m_vertexRecords, &this->m_indices }) {
        array->Retire(*this->m_frames);
    }

    for (Drawer& drawer : this->m_drawers) {
        for (Buffer& page : drawer.pages) {
            this->m_frames->Retire(page);
        }

        drawer.pages.clear();
    }

    this->m_frames->Retire(this->m_viewBlock);
    this->m_lighting.Release();
    this->ShowLighting();
    this->LeaveRecordsSet();
    this->CloseKinds();
    this->m_squares.Retire();
    // They name places in the memory that goes: the next one has none that is still read.
    this->m_places.Create(1, this->m_mostPlaces);
    this->m_holeLists.Create(SHARED_LIST_COUNT, this->m_mostPlaces);
    this->m_emptySince.reset();
}

void Ground::Update(std::chrono::steady_clock::time_point now) {
    constexpr std::chrono::seconds KEEP_EMPTY(10);

    if (this->m_placesUsed || !this->m_vertices.Capacity()) {
        this->m_emptySince.reset();
    } else if (!this->m_emptySince) {
        this->m_emptySince = now;
    } else if (now - *this->m_emptySince >= KEEP_EMPTY) {
        this->ReleaseMemory();
    }
}

void Ground::ForgetView() {
    this->m_visible.clear();
    this->m_commands.clear();
    this->m_batches.clear();
    this->m_commandSlice = {};
}

void Ground::SetPrograms(std::shared_ptr<GroundPrograms> programs) {
    this->m_nextOthers = std::move(programs);
}

void Ground::CloseKinds() {
    for (KindState& kind : this->m_kinds) {
        kind.open = false;
    }
}

Ground::DrawnBy Ground::WhoDraws(const GroundKind& kind) const {
    const std::optional<uint32_t>& drawer = this->m_kinds[kind.Number()].drawer;
    return !drawer ? DrawnBy::Nobody : *drawer == OWN ? DrawnBy::Own : DrawnBy::Others;
}

bool Ground::HasOthersForStock() {
    // Without the device nothing is known. A mix the map does not draw is never refused by the card: one that is refused tells for both.
    return !this->m_context || std::ranges::all_of(std::array{ GroundMix::Over, GroundMix::Weights }, [this](GroundMix mix) {
        const GroundKind kind = { false, mix };
        this->Decide(kind);
        return this->WhoDraws(kind) != DrawnBy::Own;
    });
}

void Ground::SetScreenPicture(GroundScreenPicture picture, VkImageView view) {
    const uint32_t number = static_cast<uint32_t>(picture);
    this->m_screenViews[number] = view;

    // Before there is a ground nobody reads the slot: Begin finds what it shows.
    if (!this->m_recordsPool) {
        return;
    }

    if (!view) {
        view = picture == GroundScreenPicture::ShadowMask ? this->m_bindless->WhiteView() : picture == GroundScreenPicture::FogGrid ? this->m_zeros.view : this->m_bindless->BlackView();
    }

    uint32_t& slot = this->m_frame.screenPictures[number];

    if (slot) {
        this->m_bindless->ReplaceImage(slot, view);
    } else {
        slot = this->m_bindless->AddImage(view);
    }
}

void Ground::SetPassPictures(VkImageView mask, VkImageView light) {
    static constexpr GroundScreenPicture PLACES[GroundLighting::PICTURES] = { GroundScreenPicture::ShadowMask, GroundScreenPicture::Light0 };
    this->m_passViews = { mask, light };

    // What the last view read may go away before the next one.
    for (uint32_t i = 0; this->m_showsPasses && i < GroundLighting::PICTURES; i++) {
        if (this->m_passViews[i] != this->m_lightingViews[i]) {
            this->m_lightingViews[i] = this->m_passViews[i];
            this->SetScreenPicture(PLACES[i], this->m_passViews[i]);
        }
    }
}

void Ground::ShowLighting() {
    static constexpr GroundScreenPicture PLACES[GroundLighting::PICTURES] = { GroundScreenPicture::ShadowMask, GroundScreenPicture::Light0 };

    this->m_showsPasses = this->m_frame.view.screenPasses;

    for (uint32_t i = 0; i < GroundLighting::PICTURES; i++) {
        const VkImageView view = this->m_showsPasses ? this->m_passViews[i] : this->m_lighting.View(static_cast<GroundLighting::Picture>(i));

        // Otherwise whoever gave another one keeps it.
        if (view != this->m_lightingViews[i]) {
            this->m_lightingViews[i] = view;
            this->SetScreenPicture(PLACES[i], view);
        }
    }
}

std::span<uint8_t> Ground::Squares(uint32_t count) {
    const size_t bytes = static_cast<size_t>(std::min(count, GROUND_MAX_LAYERS)) * GROUND_SQUARE_BYTES;

    if (this->m_squareBytes.size() < bytes) {
        this->m_squareBytes.resize(static_cast<size_t>(GROUND_MAX_LAYERS) * GROUND_SQUARE_BYTES);
    }

    return { this->m_squareBytes.data(), bytes };
}

const Ground::Chunk* Ground::FindNeighbour(const GroundChunk& chunk, int32_t rows, int32_t columns) const {
    const uint32_t row = chunk.row + static_cast<uint32_t>(rows);
    const uint32_t column = chunk.column + static_cast<uint32_t>(columns);

    // Those of another tile keep their own heights, and a wall hides the difference: a tile may be loaded long after the other.
    if (row / GROUND_CHUNKS_PER_TILE_SIDE != chunk.row / GROUND_CHUNKS_PER_TILE_SIDE || column / GROUND_CHUNKS_PER_TILE_SIDE != chunk.column / GROUND_CHUNKS_PER_TILE_SIDE) {
        return nullptr;
    }

    const auto found = this->m_byPlace.find(PlaceKey(row, column));
    return found != this->m_byPlace.end() ? &this->m_chunks[found->second] : nullptr;
}

Ground::Heights Ground::Weld(const GroundChunk& chunk) const {
    Heights heights;
    std::copy_n(chunk.heights.begin(), GROUND_HEIGHTS, heights.begin());

    // The corners first: the chunks beside give the same ones, since those were made equal when the later of the two was made.
    struct Corner {
        int32_t rows;
        int32_t columns;
        uint32_t vertex;
        std::array<float, 9> Border::* edge;
        uint32_t along;
    };

    static constexpr Corner CORNERS[] = {
        { -1, -1, 0, &Border::south, CELLS },
        { -1, 1, CELLS, &Border::south, 0 },
        { 1, -1, CELLS * GXVK_GROUND_VERTEX_STRIDE, &Border::north, CELLS },
        { 1, 1, CELLS * GXVK_GROUND_VERTEX_STRIDE + CELLS, &Border::north, 0 },
    };

    for (const Corner& corner : CORNERS) {
        if (const Chunk* const other = this->FindNeighbour(chunk, corner.rows, corner.columns)) {
            heights[corner.vertex] = (other->border.*corner.edge)[corner.along];
        }
    }

    struct Edge {
        int32_t rows;
        int32_t columns;
        uint32_t side;
        std::array<float, 9> Border::* edge;
    };

    static constexpr Edge EDGES[] = {
        { -1, 0, GXVK_GROUND_NORTH, &Border::south },
        { 1, 0, GXVK_GROUND_SOUTH, &Border::north },
        { 0, -1, GXVK_GROUND_WEST, &Border::east },
        { 0, 1, GXVK_GROUND_EAST, &Border::west },
    };

    for (const Edge& edge : EDGES) {
        if (const Chunk* const other = this->FindNeighbour(chunk, edge.rows, edge.columns)) {
            for (uint32_t i = 0; i < 9; i++) {
                heights[EdgeVertex(edge.side, i)] = (other->border.*edge.edge)[i];
            }
        }
    }

    return heights;
}

void Ground::ChunkMade(const GroundChunk& chunk) {
    if (!this->m_context) {
        return;
    }

    // A number that is none, such as -1, would take all the memory there is.
    if (chunk.number >= GROUND_CHUNK_NUMBERS) {
        return;
    }

    if (chunk.number >= this->m_chunks.size()) {
        this->m_chunks.resize(static_cast<size_t>(chunk.number) + 1);
    }

    this->ChunkGone(chunk.number);
    Chunk& kept = this->m_chunks[chunk.number];
    kept.living = true;

    if (!IsWhole(chunk)) {
        kept.values.layers = static_cast<uint32_t>(chunk.layers.size());
        return;
    }

    const Heights heights = this->Weld(chunk);

    for (uint32_t i = 0; i < 9; i++) {
        kept.border.north[i] = heights[EdgeVertex(GXVK_GROUND_NORTH, i)];
        kept.border.south[i] = heights[EdgeVertex(GXVK_GROUND_SOUTH, i)];
        kept.border.west[i] = heights[EdgeVertex(GXVK_GROUND_WEST, i)];
        kept.border.east[i] = heights[EdgeVertex(GXVK_GROUND_EAST, i)];
    }

    GroundChunkValues& values = kept.values;
    values.row = chunk.row;
    values.column = chunk.column;
    values.cornerX = Line(chunk.row);
    values.cornerY = Line(chunk.column);
    const auto [lowest, highest] = std::minmax_element(heights.begin(), heights.end());
    values.middleZ = (*lowest + *highest) * 0.5f;
    values.layers = chunk.layers.size() > GROUND_MAX_LAYERS ? 0 : static_cast<uint32_t>(chunk.layers.size());
    // One without layers is kept for the heights it shares.
    this->m_byPlace[PlaceKey(chunk.row, chunk.column)] = chunk.number;

    if (!values.layers) {
        return;
    }

    values.vertexColors = !chunk.colors.empty();
    values.bakedShadow = !chunk.bakedShadow.empty();
    kept.sides = TileSides(chunk.row, chunk.column);
    kept.hasPictures = true;

    for (uint32_t i = 0; i < values.layers; i++) {
        const GroundLayer& layer = chunk.layers[i];
        values.repeats[i] = layer.scale > 0.0f ? static_cast<float>(CELLS) / layer.scale : static_cast<float>(CELLS);
        // The color stands in for heights that are not there: its alpha says nothing about them.
        values.heightScale[i] = layer.heights ? layer.heightScale : 0.0f;
        // One without any height could never show, and where it is alone its part would be 0 of 0.
        values.heightOffset[i] = values.heightScale[i] == 0.0f && layer.heightOffset == 0.0f ? 1.0f : layer.heightOffset;
        values.movementX[i] = layer.movementX;
        values.movementY[i] = layer.movementY;
        values.reflects |= static_cast<uint32_t>(layer.reflects) << i;
        values.overbright |= static_cast<uint32_t>(layer.overbright) << i;
        kept.pictures[i] = this->AddPicture(layer.color);
        kept.pictures[GROUND_MAX_LAYERS + i] = this->AddPicture(layer.heights ? layer.heights : layer.color);
    }

    values.kind = { values.layers > GXVK_GROUND_LAYERS_PER_SET, chunk.mix, values.reflects != 0, chunk.showsOverbright && values.overbright != 0 };
    // Its programs may be on their way before a view shows it.
    this->Decide(values.kind);

    if (!this->TakePlace(chunk, heights, kept)) {
        this->LeavePlace(kept);
    }
}

bool Ground::Begin() {
    if (this->m_recordsPool) {
        return true;
    }

    if (this->m_refusedIn != this->m_frames->Current() && this->MakeCommon()) {
        return true;
    }

    this->m_refusedIn = this->m_frames->Current();
    return false;
}

bool Ground::MakeCommon() {
    // One for each time one of the two buffers grows, which doubles it: more than may be in use together. They are used again.
    constexpr uint32_t SETS = 32;
    constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(SETS);
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pool.maxSets = SETS;
    pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
    pool.pPoolSizes = SIZES.data();

    if (!this->m_zeros.handle) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = "Ground zeros";
        this->m_zeros = this->m_context->CreateImage(desc);

        if (this->m_zeros.handle) {
            const VkCommandBuffer uploads = this->m_frames->Uploads();
            const VkClearColorValue zero = {};
            const VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            Transition(uploads, this->m_zeros, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            vkCmdClearColorImage(uploads, this->m_zeros.handle, this->m_zeros.layout, &zero, 1, &all);
            Transition(uploads, this->m_zeros, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
    }

    if (!this->m_zeros.handle || !Check(vkCreateDescriptorPool(this->m_context->m_device, &pool, nullptr, &this->m_recordsPool), "vkCreateDescriptorPool")) {
        return false;
    }

    for (uint32_t i = 0; i < GROUND_SCREEN_PICTURES; i++) {
        this->SetScreenPicture(static_cast<GroundScreenPicture>(i), this->m_screenViews[i]);
    }

    this->m_mover = this->m_programs->GetProgram(Shaders::GroundMove, sizeof(Shaders::GroundMove), "GroundMove", nullptr, 0);
    return true;
}

bool Ground::ReserveRecords(uint32_t count) {
    const VkBuffer pixelsBefore = this->m_pixelRecords.Memory().handle;
    const VkBuffer verticesBefore = this->m_vertexRecords.Memory().handle;
    const bool pixels = this->m_pixelRecords.Reserve(*this->m_context, *this->m_frames, count, this->m_mostPlaces);
    const bool vertices = this->m_vertexRecords.Reserve(*this->m_context, *this->m_frames, count, this->m_mostPlaces);

    // One of the two may have grown alone.
    if (this->m_pixelRecords.Memory().handle != pixelsBefore || this->m_vertexRecords.Memory().handle != verticesBefore) {
        this->LeaveRecordsSet();
        this->RenewRecordsSet();
    }

    return pixels && vertices;
}

void Ground::LeaveRecordsSet() {
    if (this->m_recordsSet) {
        this->m_oldSets.push_back({ this->m_frames->Current(), this->m_recordsSet });
        this->m_recordsSet = VK_NULL_HANDLE;
    }
}

bool Ground::RenewRecordsSet() {
    if (!this->m_pixelRecords.Memory().handle || !this->m_vertexRecords.Memory().handle) {
        return false;
    }

    VkDescriptorSet set = VK_NULL_HANDLE;

    if (!this->m_oldSets.empty() && this->m_frames->Done(this->m_oldSets.front().submission)) {
        set = this->m_oldSets.front().set;
        this->m_oldSets.pop_front();
    } else {
        const VkDescriptorSetLayout setLayout = this->m_bindless->RecordsSetLayout();
        VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        info.descriptorPool = this->m_recordsPool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &setLayout;

        if (!Check(vkAllocateDescriptorSets(this->m_context->m_device, &info, &set), "vkAllocateDescriptorSets")) {
            return false;
        }
    }

    const VkDescriptorBufferInfo buffers[2] = { { this->m_pixelRecords.Memory().handle, 0, VK_WHOLE_SIZE }, { this->m_vertexRecords.Memory().handle, 0, VK_WHOLE_SIZE } };
    constexpr uint32_t BINDINGS[2] = { GXVK_PIXEL_RECORDS_BINDING, GXVK_VERTEX_RECORDS_BINDING };
    VkWriteDescriptorSet writes[2] = {};

    for (uint32_t i = 0; i < 2; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = BINDINGS[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &buffers[i];
    }

    vkUpdateDescriptorSets(this->m_context->m_device, 2, writes, 0, nullptr);
    this->m_recordsSet = set;
    return true;
}

bool Ground::MakeViewBlock() {
    const VkDeviceSize bytes = this->m_drawers[OTHERS].viewOffset + AlignBlock(this->m_drawers[OTHERS].sizes.view);
    this->m_viewBlock = this->m_context->CreateBuffer(bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Ground view");
    // The records have its address, and are written with the blocks.
    this->m_blockVersion++;
    return this->m_viewBlock.handle != VK_NULL_HANDLE;
}

bool Ground::TakePlace(const GroundChunk& chunk, const Heights& heights, Chunk& kept) {
    if (!this->Begin()) {
        return false;
    }

    const uint32_t number = this->m_places.Take(1, *this->m_frames);

    if (!number) {
        return false;
    }

    kept.place = number - 1;
    this->m_placesUsed++;

    if (!this->m_hasOrigin) {
        this->m_hasOrigin = true;
        this->m_origin = { kept.values.cornerX, kept.values.cornerY, 0.0f };
        this->m_origins++;
    }

    return this->m_vertices.Reserve(*this->m_context, *this->m_frames, number, this->m_mostPlaces) && this->ReserveRecords(number) && this->WriteVertices(chunk, heights, kept)
        && this->WriteIndices(chunk, kept) && this->WriteSquares(chunk, kept);
}

bool Ground::WriteVertices(const GroundChunk& chunk, const Heights& heights, const Chunk& kept) {
    const uint32_t walls = static_cast<uint32_t>(std::popcount(kept.sides));
    const uint32_t count = GXVK_GROUND_VERTICES + walls * GXVK_GROUND_SIDE_VERTICES;
    const std::array<float, 17> linesX = Lines(chunk.row, this->m_origin.x);
    const std::array<float, 17> linesY = Lines(chunk.column, this->m_origin.y);
    std::array<GroundVertexGpu, GXVK_GROUND_VERTEX_ROOM> vertices;

    for (uint32_t i = 0; i < GXVK_GROUND_VERTICES; i++) {
        const uint32_t row = i / GXVK_GROUND_VERTEX_STRIDE;
        const uint32_t place = i % GXVK_GROUND_VERTEX_STRIDE;
        const bool centre = place > CELLS;
        // The doubled middle grey of the programs, which changes nothing, for a chunk without colors.
        const CImVector color = chunk.colors.empty() ? CImVector{ 0x7F, 0x7F, 0x7F, 0xFF } : chunk.colors[i];
        // Some programs hand the alpha on to the target.
        constexpr uint32_t OPAQUE_ALPHA = 0xFF000000;
        vertices[i] = { linesX[row * 2 + centre], linesY[centre ? (place - CELLS - 1) * 2 + 1 : place * 2], heights[i], PackNormal(&chunk.normals[i * 3]),
            static_cast<uint32_t>(color.b) | static_cast<uint32_t>(color.g) << 8 | static_cast<uint32_t>(color.r) << 16 | OPAQUE_ALPHA };
    }

    uint32_t foot = GXVK_GROUND_VERTICES;

    for (uint32_t side : { GXVK_GROUND_NORTH, GXVK_GROUND_SOUTH, GXVK_GROUND_WEST, GXVK_GROUND_EAST }) {
        for (uint32_t i = 0; i < GXVK_GROUND_SIDE_VERTICES && (kept.sides & side); i++) {
            vertices[foot] = vertices[EdgeVertex(side, i)];
            vertices[foot++].z -= WALL_HEIGHT;
        }
    }

    const uint32_t bytes = count * sizeof(GroundVertexGpu);
    const std::span<uint8_t> to = this->m_vertices.Write(*this->m_frames, kept.place, bytes);

    if (!to.empty()) {
        memcpy(to.data(), vertices.data(), bytes);
    }

    return !to.empty();
}

bool Ground::WriteIndices(const GroundChunk& chunk, Chunk& kept) {
    std::array<uint16_t, LIST_INDICES> list;

    if (!this->m_indices.Capacity()) {
        if (!this->m_indices.Reserve(*this->m_context, *this->m_frames, SHARED_LIST_COUNT, this->m_mostPlaces)) {
            return false;
        }

        for (uint32_t i = 0; i < SHARED_LIST_COUNT; i++) {
            const uint32_t bytes = MakeIndices(0, SHARED_LISTS[i], list) * sizeof(uint16_t);
            const std::span<uint8_t> to = this->m_indices.Write(*this->m_frames, i, bytes);

            if (to.empty()) {
                // The lists before this one are on their way to it.
                this->m_indices.Retire(*this->m_frames);
                return false;
            }

            memcpy(to.data(), list.data(), bytes);
        }
    }

    kept.indexCount = MakeIndices(chunk.holes, kept.sides, list);

    if (!chunk.holes) {
        kept.indexList = static_cast<uint32_t>(std::find(std::begin(SHARED_LISTS), std::end(SHARED_LISTS), kept.sides) - std::begin(SHARED_LISTS));
        return true;
    }

    kept.indexList = this->m_holeLists.Take(1, *this->m_frames);

    if (!kept.indexList || !this->m_indices.Reserve(*this->m_context, *this->m_frames, kept.indexList + 1, SHARED_LIST_COUNT + this->m_mostPlaces)) {
        return false;
    }

    // All of it may be a hole.
    if (!kept.indexCount) {
        return true;
    }

    const uint32_t bytes = kept.indexCount * sizeof(uint16_t);
    const std::span<uint8_t> to = this->m_indices.Write(*this->m_frames, kept.indexList, bytes);

    if (!to.empty()) {
        memcpy(to.data(), list.data(), bytes);
    }

    return !to.empty();
}

bool Ground::WriteSquares(const GroundChunk& chunk, Chunk& kept) {
    const auto weights = [&chunk](uint32_t layer) {
        return layer < chunk.layers.size() ? chunk.weights.subspan((layer - 1) * GROUND_SQUARE_BYTES, GROUND_SQUARE_BYTES) : std::span<const uint8_t>();
    };

    // Otherwise the black picture says the same.
    if (kept.values.layers > 1 || kept.values.bakedShadow) {
        const std::span<const uint8_t> channels[4] = { weights(1), weights(2), weights(3), chunk.bakedShadow };
        kept.squares[0] = this->m_squares.Take();

        if (!kept.squares[0] || !this->m_squares.Fill(kept.squares[0], channels, { 0, 0, 0, 255 })) {
            return false;
        }
    }

    if (kept.values.kind.manyLayers) {
        // Like in the first square, where the first layer of the set would be in the alpha if it had weights of its own.
        const std::span<const uint8_t> channels[4] = { weights(5), weights(6), weights(7), weights(4) };
        kept.squares[1] = this->m_squares.Take();

        if (!kept.squares[1] || !this->m_squares.Fill(kept.squares[1], channels, { 0, 0, 0, 0 })) {
            return false;
        }
    }

    return true;
}

uint32_t Ground::AddPicture(HTEXTURE texture) {
    const auto [found, isNew] = this->m_pictureOf.try_emplace(texture, 0);

    if (isNew) {
        if (this->m_freePictures.empty()) {
            found->second = static_cast<uint32_t>(this->m_pictures.size());
            this->m_pictures.emplace_back();
        } else {
            found->second = this->m_freePictures.back();
            this->m_freePictures.pop_back();
        }

        this->m_pictures[found->second] = { texture };
    }

    this->m_pictures[found->second].users++;
    return found->second;
}

void Ground::RemovePicture(uint32_t index) {
    Picture& picture = this->m_pictures[index];

    if (!--picture.users) {
        this->m_pictureOf.erase(picture.texture);
        picture = {};
        this->m_freePictures.push_back(index);
    }
}

void Ground::LeavePlace(Chunk& kept) {
    if (kept.place == NONE) {
        return;
    }

    if (kept.runSlots) {
        this->m_bindless->RemoveRun(kept.values.pictures, kept.runSlots);
        kept.runSlots = 0;
    }

    for (uint32_t& square : kept.squares) {
        if (square) {
            this->m_squares.Free(square);
            square = 0;
        }
    }

    if (kept.indexList >= SHARED_LIST_COUNT) {
        this->m_holeLists.Free(kept.indexList, 1, *this->m_frames);
    }

    kept.indexList = 0;
    this->m_places.Free(kept.place + 1, 1, *this->m_frames);
    kept.place = NONE;

    // The next one may be anywhere.
    if (!--this->m_placesUsed) {
        this->m_hasOrigin = false;
        this->CloseKinds();
    }
}

void Ground::ChunkGone(uint32_t number) {
    if (number >= this->m_chunks.size() || !this->m_chunks[number].living) {
        return;
    }

    Chunk& kept = this->m_chunks[number];
    this->LeavePlace(kept);

    if (const auto found = this->m_byPlace.find(PlaceKey(kept.values.row, kept.values.column)); found != this->m_byPlace.end() && found->second == number) {
        this->m_byPlace.erase(found);
    }

    if (kept.hasPictures) {
        for (uint32_t i = 0; i < kept.values.layers; i++) {
            this->RemovePicture(kept.pictures[i]);
            this->RemovePicture(kept.pictures[GROUND_MAX_LAYERS + i]);
        }
    }

    kept = {};
}

uint32_t Ground::FirstVertex(uint32_t number) const {
    return this->m_chunks[number].place * GXVK_GROUND_VERTEX_ROOM;
}

void Ground::BeginRewrite() {
    if (!this->m_rewriting) {
        WaitForDraws(this->m_frames->Uploads());
        this->m_rewriting = true;
    }
}

void Ground::WantPictures(std::span<const uint32_t> visible, bool first) {
    if (first) {
        // Often enough for who counts in seconds.
        constexpr std::chrono::milliseconds MARK_TIME(250);
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        this->m_marksShown = now - this->m_lastShown >= MARK_TIME;
        this->m_lastShown = this->m_marksShown ? now : this->m_lastShown;
    }

    for (uint32_t number : visible) {
        if (number >= this->m_chunks.size()) {
            continue;
        }

        Chunk& chunk = this->m_chunks[number];

        if (chunk.place == NONE || (chunk.wanted && !this->m_marksShown)) {
            continue;
        }

        for (uint32_t i = 0; i < chunk.values.layers; i++) {
            for (uint32_t index : { chunk.pictures[i], chunk.pictures[GROUND_MAX_LAYERS + i] }) {
                Picture& picture = this->m_pictures[index];
                this->m_newPictures |= !picture.wanted;
                picture.wanted = true;
                picture.shown = true;
            }
        }

        chunk.wanted = true;
    }
}

void Ground::LookAtPictures(bool all) {
    if (!all && !this->m_newPictures) {
        return;
    }

    this->m_newPictures = false;

    for (size_t i = 0; i < this->m_pictures.size(); i++) {
        if (!this->m_pictures[i].wanted || (this->m_pictures[i].changed && !all)) {
            continue;
        }

        // The first use of a texture may run functions of the game, and those may have chunks made or gone.
        const HTEXTURE texture = this->m_pictures[i].texture;
        const bool shown = this->m_pictures[i].shown;
        this->m_pictures[i].shown = false;
        const GroundPicture image = this->m_find(this->m_findParam, texture, shown);

        if (i >= this->m_pictures.size() || this->m_pictures[i].texture != texture) {
            continue;
        }

        Picture& picture = this->m_pictures[i];

        if (!picture.changed || image.number != picture.image.number || image.view != picture.image.view) {
            picture.image = image;
            picture.changed = ++this->m_pictureChanges;
        }
    }
}

void Ground::BeginSubmission(const GroundView& view, const GroundTables& tables) {
    this->m_submission = this->m_frames->Current();
    this->m_rewriting = false;
    this->m_writing = {};

    if (this->m_frame.layerSampler != tables.layerSampler || this->m_frame.clampSampler != tables.clampSampler) {
        this->m_blockVersion++;
    }

    if (this->m_blockWidth != view.width || this->m_blockHeight != view.height) {
        this->m_sizeVersion++;
    }

    // What a view of a former submission found out. Nothing of this one is written yet.
    for (const KindState& state : this->m_kinds) {
        if (const std::optional<GroundKind> refused = state.refused) {
            this->GiveToOwn(*refused);
        }
    }

    if (this->m_nextOthers) {
        this->m_blockVersion++;

        // Their blocks have other sizes. The next ones are made as they are needed.
        for (Drawer& drawer : this->m_drawers) {
            for (Buffer& page : drawer.pages) {
                this->m_frames->Retire(page);
            }

            drawer.pages.clear();
        }

        this->m_frames->Retire(this->m_viewBlock);
        this->SetDrawers();
    }

    this->m_blockWidth = view.width;
    this->m_blockHeight = view.height;
    this->m_frame.layerSampler = tables.layerSampler;
    this->m_frame.clampSampler = tables.clampSampler;
    this->LookAtPictures(true);
    this->MoveOrigin(view.camera.place);
}

void Ground::MoveOrigin(const C3Vector& camera) {
    // Asked for before it is needed.
    const VkPipeline mover = this->m_mover ? this->m_pipelines.GetCompute(this->m_mover) : VK_NULL_HANDLE;

    if (!mover || (std::fabs(camera.x - this->m_origin.x) <= ORIGIN_REACH && std::fabs(camera.y - this->m_origin.y) <= ORIGIN_REACH)) {
        return;
    }

    const auto nearest = [](float place) {
        const float line = std::round((Line(0) - place) / GXVK_GROUND_CHUNK_SIDE);
        return static_cast<uint32_t>(std::clamp(line, 0.0f, static_cast<float>(GROUND_CHUNKS_PER_MAP_SIDE)));
    };

    const C3Vector origin = { Line(nearest(camera.x)), Line(nearest(camera.y)), 0.0f };

    // A camera beyond the map has the border of it, once.
    if (origin.x == this->m_origin.x && origin.y == this->m_origin.y) {
        return;
    }

    const C3Vector before = this->m_origin;
    this->m_origin = origin;

    if (!this->MoveVertices(mover)) {
        this->m_origin = before;
        return;
    }

    this->m_origins++;
}

bool Ground::MoveVertices(VkPipeline mover) {
    const Slice slice = this->m_frames->Upload(static_cast<VkDeviceSize>(this->m_placesUsed) * sizeof(GroundMoveGpu), 16);

    if (!slice.data) {
        return false;
    }

    uint8_t* to = slice.data;

    for (const Chunk& chunk : this->m_chunks) {
        if (chunk.place == NONE) {
            continue;
        }

        const GroundChunkValues& values = chunk.values;
        GroundMoveGpu move = {};
        move.linesX[0] = values.cornerX - this->m_origin.x;
        move.linesX[1] = Line(values.row + 1) - this->m_origin.x;
        move.linesY[0] = values.cornerY - this->m_origin.y;
        move.linesY[1] = Line(values.column + 1) - this->m_origin.y;
        move.firstVertex = chunk.place * GXVK_GROUND_VERTEX_ROOM;
        move.flags = chunk.sides;

        // Blocks of another version are written before they are read.
        if (chunk.blockVersion == this->m_blockVersion) {
            const Drawer& drawer = this->m_drawers[chunk.drawer];
            const std::array<float, 4> corner = drawer.programs->CornerRow(this->m_origin, values);
            std::copy(corner.begin(), corner.end(), move.corner);
            move.placement.address = this->Addresses(chunk).placement + drawer.sizes.cornerRow;
            move.flags |= GXVK_GROUND_MOVE_PLACEMENT;
        }

        memcpy(to, &move, sizeof(move));
        to += sizeof(move);
    }

    this->BeginRewrite();
    const VkCommandBuffer uploads = this->m_frames->Uploads();
    // Those that were made in this submission.
    WaitForWrites(uploads);
    GroundMovePush push = {};
    push.moves.address = slice.address;
    push.vertices.address = this->m_vertices.Memory().address;
    vkCmdBindPipeline(uploads, VK_PIPELINE_BIND_POINT_COMPUTE, mover);
    vkCmdPushConstants(uploads, this->m_bindless->Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
    constexpr uint32_t GROUP = 64;
    vkCmdDispatch(uploads, (GXVK_GROUND_VERTEX_ROOM + GROUP - 1) / GROUP, this->m_placesUsed, 1);
    ShowWrites(uploads, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    return true;
}

GroundAddresses Ground::Addresses(const Chunk& chunk) const {
    const Drawer& drawer = this->m_drawers[chunk.drawer];
    const VkDeviceSize layers = AlignBlock(drawer.sizes.layers);
    const VkDeviceSize bytes = layers + AlignBlock(drawer.sizes.placement);
    const VkDeviceAddress first = drawer.pages[chunk.place / PAGE_CHUNKS].address + chunk.place % PAGE_CHUNKS * bytes;
    return { this->m_viewBlock.address + drawer.viewOffset, first, first + layers };
}

bool Ground::MakeRun(Chunk& chunk) {
    if (chunk.runSlots) {
        this->m_bindless->RemoveRun(chunk.values.pictures, chunk.runSlots);
        chunk.runSlots = 0;
    }

    std::array<VkDescriptorImageInfo, GXVK_GROUND_SLOTS_MANY_LAYERS> images;
    images.fill({ VK_NULL_HANDLE, this->m_bindless->BlackView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });

    for (uint32_t set = 0; set < 2; set++) {
        if (chunk.squares[set]) {
            images[set * GXVK_GROUND_SECOND_SET_SLOT + GXVK_GROUND_WEIGHTS_SLOT] = this->m_squares.View(chunk.squares[set]);
        }
    }

    for (uint32_t i = 0; i < chunk.values.layers; i++) {
        const uint32_t slot = i / GXVK_GROUND_LAYERS_PER_SET * GXVK_GROUND_SECOND_SET_SLOT + i % GXVK_GROUND_LAYERS_PER_SET;
        images[slot + GXVK_GROUND_COLORS_SLOT].imageView = this->m_pictures[chunk.pictures[i]].image.view;
        images[slot + GXVK_GROUND_HEIGHTS_SLOT].imageView = this->m_pictures[chunk.pictures[GROUND_MAX_LAYERS + i]].image.view;
    }

    const uint32_t count = chunk.values.kind.manyLayers ? GXVK_GROUND_SLOTS_MANY_LAYERS : GXVK_GROUND_SLOTS_FEW_LAYERS;
    const uint32_t first = this->m_bindless->AddRun({ images.data(), count });

    if (!first) {
        return false;
    }

    chunk.values.pictures = first;
    chunk.runSlots = count;
    chunk.runMade = this->m_pictureChanges;
    return true;
}

bool Ground::WriteBlocks(Chunk& chunk, bool layersAlone) {
    Drawer& drawer = this->m_drawers[chunk.drawer];
    const uint32_t number = chunk.place / PAGE_CHUNKS;
    const VkDeviceSize layers = AlignBlock(drawer.sizes.layers);
    const VkDeviceSize bytes = layers + AlignBlock(drawer.sizes.placement);

    if (number >= drawer.pages.size()) {
        drawer.pages.resize(number + 1);
    }

    Buffer& page = drawer.pages[number];

    if (!page.handle) {
        if (this->m_refusedIn == this->m_frames->Current()) {
            return false;
        }

        page = this->m_context->CreateBuffer(PAGE_CHUNKS * bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Ground blocks");

        if (!page.handle) {
            this->m_refusedIn = this->m_frames->Current();
            return false;
        }
    }

    const std::span<uint8_t> to = CopyTo(*this->m_frames, this->m_frames->Uploads(), page, chunk.place % PAGE_CHUNKS * bytes, static_cast<uint32_t>(layersAlone ? layers : bytes));

    if (to.empty()) {
        return false;
    }

    drawer.programs->FillLayers(this->m_frame, chunk.values, to.first(drawer.sizes.layers));
    chunk.sizeVersion = this->m_sizeVersion;

    if (!layersAlone) {
        drawer.programs->FillPlacement(this->m_frame, chunk.values, to.subspan(layers, drawer.sizes.placement));
    }

    return true;
}

bool Ground::WriteRecord(const Chunk& chunk) {
    const std::span<uint8_t> pixel = this->m_pixelRecords.Write(*this->m_frames, chunk.place, GXVK_RECORD_BYTES);
    const std::span<uint8_t> vertex = this->m_vertexRecords.Write(*this->m_frames, chunk.place, GXVK_RECORD_BYTES);

    if (pixel.empty() || vertex.empty()) {
        return false;
    }

    const GroundPrograms& programs = *this->m_drawers[chunk.drawer].programs;
    const GroundAddresses blocks = this->Addresses(chunk);
    programs.FillPixelRecord(this->m_frame, chunk.values, blocks, pixel);
    programs.FillVertexRecord(this->m_frame, chunk.values, blocks, vertex);
    this->m_recordsWritten++;
    return true;
}

bool Ground::RefreshSize(Chunk& chunk) {
    if (chunk.sizeVersion == this->m_sizeVersion || !this->m_drawers[chunk.drawer].sizes.sizeInLayers) {
        return true;
    }

    this->BeginRewrite();
    return this->WriteBlocks(chunk, true);
}

bool Ground::Refresh(Chunk& chunk, uint32_t drawer, bool drawn) {
    bool recordIsOld = false;

    if (chunk.looked != this->m_pictureChanges || !chunk.runSlots) {
        bool changed = !chunk.runSlots;

        for (uint32_t i = 0; i < chunk.values.layers; i++) {
            for (uint32_t index : { chunk.pictures[i], chunk.pictures[GROUND_MAX_LAYERS + i] }) {
                const Picture& picture = this->m_pictures[index];

                if (!picture.image.view) {
                    this->m_leftOut.loading++;
                    return false;
                }

                changed |= picture.changed > chunk.runMade;
            }
        }

        if (changed && !this->MakeRun(chunk)) {
            this->m_leftOut.noSlots++;
            return false;
        }

        chunk.looked = this->m_pictureChanges;
        recordIsOld = changed;
    }

    const bool blocksAreOld = chunk.blockVersion != this->m_blockVersion || chunk.drawer != drawer;
    chunk.drawer = drawer;

    if (blocksAreOld || recordIsOld) {
        this->BeginRewrite();
        const bool written = (!blocksAreOld || this->WriteBlocks(chunk)) && this->WriteRecord(chunk);
        chunk.blockVersion = written ? this->m_blockVersion : 0;

        if (blocksAreOld) {
            chunk.moved = this->m_submission;
        }

        if (!written) {
            this->m_leftOut.noRoom++;
            return false;
        }
    }

    if (drawn && !this->RefreshSize(chunk)) {
        this->m_leftOut.noRoom++;
        return false;
    }

    if (chunk.moved != this->m_submission && chunk.values.Moves()) {
        const Drawer& from = this->m_drawers[drawer];
        const Buffer& page = from.pages[chunk.place / PAGE_CHUNKS];
        this->BeginRewrite();
        const std::span<uint8_t> to = CopyTo(*this->m_frames, this->m_frames->Uploads(), page, this->Addresses(chunk).placement - page.address, from.sizes.placement);

        // Without memory for it the layers stay where they were.
        if (!to.empty()) {
            from.programs->FillPlacement(this->m_frame, chunk.values, to);
        }

        chunk.moved = this->m_submission;
    }

    return true;
}

bool Ground::WriteView(bool first) {
    // The draws of a former view of the same submission read the block as it was: the next one is written between them.
    const VkCommandBuffer commands = first ? this->m_frames->Uploads() : this->m_frames->Commands();

    if (first) {
        this->BeginRewrite();
    } else {
        WaitForDraws(commands);
    }

    const std::span<uint8_t> to = CopyTo(*this->m_frames, commands, this->m_viewBlock, 0, static_cast<uint32_t>(this->m_viewBlock.size));

    if (to.empty()) {
        return false;
    }

    for (const Drawer& drawer : this->m_drawers) {
        if (drawer.programs) {
            drawer.programs->FillView(this->m_frame, to.subspan(drawer.viewOffset, drawer.sizes.view));
        }
    }

    if (!first) {
        ShowWrites(commands, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    }

    return true;
}

void Ground::GiveToOwn(const GroundKind& kind) {
    const GroundPrograms::Found own = this->m_drawers[OWN].programs->Find(*this->m_programs, kind);
    this->m_kinds[kind.Number()] = { OWN, own.vertex, own.pixel, false };
}

void Ground::Decide(const GroundKind& kind) {
    KindState& state = this->m_kinds[kind.Number()];
    using State = GroundPrograms::Found::State;

    // Those that are to come may have programs for it.
    if (state.drawer || this->m_nextOthers) {
        return;
    }

    const Drawer& others = this->m_drawers[OTHERS];
    const GroundPrograms::Found found = others.programs ? others.programs->Find(*this->m_programs, kind) : GroundPrograms::Found();

    if (found.state == State::Ready) {
        state = { OTHERS, found.vertex, found.pixel, false };
    } else if (found.state == State::Never) {
        this->GiveToOwn(kind);
    }
}

VkPipeline Ground::FindPipeline(const GroundKind& kind, const TargetFormats& targets, bool first) {
    this->Decide(kind);
    const KindState& state = this->m_kinds[kind.Number()];

    if (!state.vertex || !state.pixel) {
        return VK_NULL_HANDLE;
    }

    PipelineDesc desc;
    desc.vertex = state.vertex;
    desc.pixel = state.pixel;
    desc.records = true;
    desc.attributeCount = 3;
    desc.attributes[0] = { GXVK_GROUND_POSITION, 0, offsetof(GroundVertexGpu, x), VK_FORMAT_R32G32B32_SFLOAT };
    desc.attributes[1] = { GXVK_GROUND_NORMAL, 0, offsetof(GroundVertexGpu, normal), VK_FORMAT_R8G8B8A8_SNORM };
    desc.attributes[2] = { GXVK_GROUND_COLOR, 0, offsetof(GroundVertexGpu, color), VK_FORMAT_B8G8R8A8_UNORM };
    desc.samples = targets.samples;
    desc.colorFormat = targets.color;
    desc.depthFormat = targets.depth;

    if (state.drawer == OWN) {
        return this->m_pipelines.Get(desc);
    }

    bool refused = false;
    const VkPipeline pipeline = this->m_pipelines.Get(desc, &refused);

    if (!refused) {
        return pipeline;
    }

    // What an earlier view of this submission has written is not written once more in it.
    if (!first) {
        this->m_kinds[kind.Number()].refused = kind;
        return VK_NULL_HANDLE;
    }

    this->GiveToOwn(kind);
    return this->FindPipeline(kind, targets, first);
}

bool Ground::MakeCommands(const std::array<VkPipeline, GroundKind::COUNT>& pipelines) {
    struct Range {
        uint32_t first = UINT32_MAX;
        uint32_t last = 0;
        uint32_t command = 0;
    };

    std::array<Range, GroundKind::COUNT> ranges;

    for (const Visible& chunk : this->m_visible) {
        Range& range = ranges[chunk.kind];
        range.first = std::min(range.first, chunk.place);
        range.last = std::max(range.last, chunk.place);
    }

    uint32_t count = 0;

    for (uint32_t i = 0; i < GroundKind::COUNT; i++) {
        if (ranges[i].first != UINT32_MAX) {
            const uint32_t commands = ranges[i].last - ranges[i].first + 1;
            ranges[i].command = count;
            this->m_batches.push_back({ pipelines[i], ranges[i].first, count, commands, i });
            count += commands;
        }
    }

    // The number of a draw in its call is that of its record: places the view does not show get a draw of nothing.
    this->m_commands.assign(count, VkDrawIndexedIndirectCommand());

    for (const Visible& chunk : this->m_visible) {
        const Range& range = ranges[chunk.kind];
        this->m_commands[range.command + chunk.place - range.first] = { chunk.indexCount, 1, chunk.indexList * LIST_INDICES, static_cast<int32_t>(chunk.place * GXVK_GROUND_VERTEX_ROOM), 0 };
    }

    if (this->m_commands.empty()) {
        return true;
    }

    const VkDeviceSize bytes = this->m_commands.size() * sizeof(VkDrawIndexedIndirectCommand);
    this->m_commandSlice = this->m_frames->Upload(bytes, 16);

    if (this->m_commandSlice.data) {
        memcpy(this->m_commandSlice.data, this->m_commands.data(), bytes);
    }

    return this->m_commandSlice.data != nullptr;
}

void Ground::PrepareLighting(bool first) {
    const GroundView& view = this->m_frame.view;
    GroundLightingView lighting;
    lighting.tables = this->m_push.tables.address;
    lighting.view = this->m_push.view;
    lighting.light = this->m_frame.light;
    lighting.shift = { -this->m_frame.scene.x, -this->m_frame.scene.y, -this->m_frame.scene.z };
    // The passes over the screen make both for a view that has them.
    lighting.hasShadow = view.hasShadow && !view.screenPasses;
    lighting.hasLamps = view.lamps != 0 && !view.screenPasses;
    lighting.lampsOfChunk = view.lampsOfChunk;
    lighting.width = this->m_blockWidth;
    lighting.height = this->m_blockHeight;
    lighting.scale = view.lightingScale;
    lighting.time = view.time;
    this->m_lightingChunks.clear();

    // Our own programs have the maps and the lamps themselves.
    const bool hasReader = std::ranges::any_of(this->m_visible, [this](const Visible& chunk) { return this->m_kinds[chunk.kind].drawer == OTHERS; });

    if (hasReader && (lighting.hasShadow || lighting.hasLamps)) {
        for (const Visible& visible : this->m_visible) {
            const GroundChunkValues& values = this->m_chunks[visible.number].values;
            constexpr float HALF = GXVK_GROUND_CHUNK_SIDE * 0.5f;
            this->m_lightingChunks.push_back({ visible.indexCount, visible.indexList * LIST_INDICES, static_cast<int32_t>(visible.place * GXVK_GROUND_VERTEX_ROOM),
                { values.cornerX - this->m_origin.x - HALF, values.cornerY - this->m_origin.y - HALF, values.middleZ - this->m_origin.z } });
        }
    }

    this->m_lighting.Prepare(lighting, this->m_lightingChunks, first);
    this->ShowLighting();
}

void Ground::DrawLighting(VkCommandBuffer commands, const VkViewport& viewport) {
    if (this->NeedsLighting()) {
        this->m_lighting.Draw(commands, viewport, this->m_vertices.Memory().handle, this->m_indices.Memory().handle);
    }
}

std::span<const uint32_t> Ground::Prepare(const GroundView& view, const GroundTables& tables, const TargetFormats& targets, std::span<const uint32_t> visible) {
    // It may be what the last call gave back.
    this->m_asked.assign(visible.begin(), visible.end());
    this->m_left.clear();
    this->m_leftOut = {};
    this->ForgetView();

    if (!this->m_context || !this->m_placesUsed || !tables.tables) {
        this->m_leftOut.noRoom = static_cast<uint32_t>(this->m_asked.size());
        this->m_left = this->m_asked;
        return this->m_left;
    }

    const bool first = !this->HasViewInSubmission();
    this->WantPictures(this->m_asked, first);

    if (first) {
        this->BeginSubmission(view, tables);
    } else {
        // What was drawn in this submission keeps the pictures it was drawn with.
        this->LookAtPictures(false);
    }

    this->m_frame.view = view;
    this->m_frame.light = tables.light;
    this->m_frame.origin = this->m_origin;
    this->m_frame.eye = view.camera.place - this->m_origin;
    this->m_frame.scene = view.origin - this->m_origin;
    this->m_frame.groundToView = LookFrom(view.camera.turn, this->m_frame.eye);
    this->m_frame.lastGroundToView = LookFrom(view.lastCamera.turn, view.lastCamera.place - this->m_origin);
    this->m_push.view = tables.view;
    this->m_push.tables.address = tables.tables;
    this->m_push.lampsOfChunk = std::min(view.lampsOfChunk, static_cast<uint32_t>(GXVK_GROUND_MOST_LAMPS));

    std::array<VkPipeline, GroundKind::COUNT> pipelines = {};
    std::array<bool, GroundKind::COUNT> asked = {};
    std::array<bool, GroundKind::COUNT> late = {};
    // What could not be made before may be now.
    const bool canDraw = (this->m_recordsSet || this->RenewRecordsSet()) && (this->m_viewBlock.handle || this->MakeViewBlock()) && this->WriteView(first);
    this->m_frame.view.width = this->m_blockWidth;
    this->m_frame.view.height = this->m_blockHeight;

    for (uint32_t number : this->m_asked) {
        Chunk* const chunk = number < this->m_chunks.size() && this->m_chunks[number].living ? &this->m_chunks[number] : nullptr;

        if (chunk && !chunk->values.layers) {
            this->m_leftOut.noLayers++;
        } else if (!chunk || chunk->place == NONE || !canDraw) {
            this->m_leftOut.noRoom++;
        } else {
            const uint32_t kind = chunk->values.kind.Number();

            if (!asked[kind]) {
                asked[kind] = true;
                pipelines[kind] = this->FindPipeline(chunk->values.kind, targets, first);
            }

            const KindState& state = this->m_kinds[kind];
            const bool isWritten = state.drawer == chunk->drawer && chunk->blockVersion == this->m_blockVersion;

            if (!state.drawer) {
                this->m_leftOut.noPipeline++;
            } else if (!state.open && !isWritten && this->m_writing >= MOST_WRITING) {
                late[kind] = true;
                (pipelines[kind] ? this->m_leftOut.unwritten : this->m_leftOut.noPipeline)++;
            } else if (const auto start = std::chrono::steady_clock::now(); this->Refresh(*chunk, *state.drawer, state.open)) {
                this->m_writing += state.open || isWritten ? std::chrono::steady_clock::duration() : std::chrono::steady_clock::now() - start;

                if (pipelines[kind]) {
                    this->m_visible.push_back({ number, kind, chunk->place, chunk->indexList, chunk->indexCount });
                    continue;
                }

                this->m_leftOut.noPipeline++;
            }
        }

        this->m_left.push_back(number);
    }

    // A kind begins with all that the view shows of it: its chunks do not appear a part at a time.
    for (uint32_t i = 0; i < GroundKind::COUNT; i++) {
        this->m_kinds[i].open |= pipelines[i] && !late[i];
    }

    std::erase_if(this->m_visible, [this, &late](const Visible& chunk) {
        // Those written ahead may have a former size.
        const bool hasSize = !late[chunk.kind] && this->RefreshSize(this->m_chunks[chunk.number]);

        if (!hasSize) {
            (late[chunk.kind] ? this->m_leftOut.unwritten : this->m_leftOut.noRoom)++;
            this->m_left.push_back(chunk.number);
        }

        return !hasSize;
    });

    if (!this->MakeCommands(pipelines)) {
        for (const Visible& chunk : this->m_visible) {
            this->m_left.push_back(chunk.number);
        }

        this->m_leftOut.noRoom += this->Kept();
        this->ForgetView();
    }

    this->PrepareLighting(first);
    // It is the caller's.
    this->m_frame.view.fogs = {};
    return this->m_left;
}

uint32_t Ground::Draw(VkCommandBuffer commands) {
    // What the commands and the tables of another submission lay in may be another's by now, and the origin may move before this one's draws.
    if (this->m_commands.empty() || !this->HasViewInSubmission()) {
        return 0;
    }

    constexpr uint32_t COMMAND_BYTES = sizeof(VkDrawIndexedIndirectCommand);
    const Slice& slice = this->m_commandSlice;
    const VkPipelineLayout layout = this->m_bindless->RecordsLayout();
    const VkBuffer vertices = this->m_vertices.Memory().handle;
    const VkDeviceSize offset = 0;
    const VkDeviceSize stride = sizeof(GroundVertexGpu);
    vkCmdBindVertexBuffers2(commands, 0, 1, &vertices, &offset, nullptr, &stride);
    vkCmdBindIndexBuffer(commands, this->m_indices.Memory().handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, GXVK_RECORDS_SET, 1, &this->m_recordsSet, 0, nullptr);
    vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, 0, sizeof(this->m_push), &this->m_push);
    const uint32_t most = this->m_context->m_properties.limits.maxDrawIndirectCount;

    for (const Batch& batch : this->m_batches) {
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, batch.pipeline);

        for (uint32_t done = 0; done < batch.commands;) {
            const uint32_t count = std::min(batch.commands - done, most);
            const uint32_t firstRecord = batch.firstPlace + done;
            vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, offsetof(GroundPush, firstRecord), sizeof(firstRecord), &firstRecord);
            vkCmdDrawIndexedIndirect(commands, slice.buffer, slice.offset + static_cast<VkDeviceSize>(batch.firstCommand + done) * COMMAND_BYTES, count, COMMAND_BYTES);
            done += count;
        }
    }

    return static_cast<uint32_t>(this->m_visible.size());
}

bool Ground::PreparePrepass(const TargetFormats& targets) {
    const Drawer& others = this->m_drawers[OTHERS];
    this->m_prepassPipeline = VK_NULL_HANDLE;

    // Those that are to come may have other programs.
    if (!this->m_context || !others.programs || this->m_nextOthers) {
        return false;
    }

    const GroundPrograms::Found found = others.programs->FindPrepass(*this->m_programs);

    if (found.state != GroundPrograms::Found::State::Ready) {
        return false;
    }

    PipelineDesc desc;
    desc.vertex = found.vertex;
    desc.pixel = found.pixel;
    desc.records = true;
    desc.attributeCount = 2;
    desc.attributes[0] = { static_cast<uint8_t>(ModernPrograms::GROUND_PREPASS_PLACE_LOCATION), 0, offsetof(GroundVertexGpu, x), VK_FORMAT_R32G32B32_SFLOAT };
    desc.attributes[1] = { static_cast<uint8_t>(ModernPrograms::GROUND_PREPASS_NORMAL_LOCATION), 0, offsetof(GroundVertexGpu, normal), VK_FORMAT_R8G8B8A8_SNORM };
    desc.SetTargets(targets);
    this->m_prepassPipeline = this->m_pipelines.Get(desc);
    return this->m_prepassPipeline != VK_NULL_HANDLE;
}

uint32_t Ground::DrawPrepass(VkCommandBuffer commands) {
    if (this->m_commands.empty() || !this->HasViewInSubmission() || !this->m_prepassPipeline) {
        return 0;
    }

    constexpr uint32_t COMMAND_BYTES = sizeof(VkDrawIndexedIndirectCommand);
    const Slice& slice = this->m_commandSlice;
    const VkPipelineLayout layout = this->m_bindless->RecordsLayout();
    const VkBuffer vertices = this->m_vertices.Memory().handle;
    const VkDeviceSize offset = 0;
    const VkDeviceSize stride = sizeof(GroundVertexGpu);
    vkCmdBindVertexBuffers2(commands, 0, 1, &vertices, &offset, nullptr, &stride);
    vkCmdBindIndexBuffer(commands, this->m_indices.Memory().handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, GXVK_RECORDS_SET, 1, &this->m_recordsSet, 0, nullptr);
    vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, 0, sizeof(this->m_push), &this->m_push);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_prepassPipeline);
    const uint32_t most = this->m_context->m_properties.limits.maxDrawIndirectCount;
    bool hasAll = true;
    uint32_t drawn = 0;

    for (const Batch& batch : this->m_batches) {
        // Our own programs lay their records another way, and read no picture of the passes.
        if (this->m_kinds[batch.kind].drawer != OTHERS) {
            hasAll = false;
            continue;
        }

        for (uint32_t done = 0; done < batch.commands;) {
            const uint32_t count = std::min(batch.commands - done, most);
            const uint32_t firstRecord = batch.firstPlace + done;
            vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, offsetof(GroundPush, firstRecord), sizeof(firstRecord), &firstRecord);
            vkCmdDrawIndexedIndirect(commands, slice.buffer, slice.offset + static_cast<VkDeviceSize>(batch.firstCommand + done) * COMMAND_BYTES, count, COMMAND_BYTES);
            done += count;
        }
    }

    for (const Visible& chunk : this->m_visible) {
        drawn += this->m_kinds[chunk.kind].drawer == OTHERS;
    }

    this->m_allInPrepassIn = hasAll ? this->m_submission : 0;
    return drawn;
}

Ground::Use Ground::InUse() const {
    Use use;
    use.bytes = this->m_vertices.Memory().size + this->m_pixelRecords.Memory().size + this->m_vertexRecords.Memory().size + this->m_indices.Memory().size + this->m_viewBlock.size
        + this->m_squares.Bytes() + this->m_lighting.Bytes();

    for (const Drawer& drawer : this->m_drawers) {
        for (const Buffer& page : drawer.pages) {
            use.bytes += page.size;
        }
    }

    use.places = this->m_placesUsed;
    use.slotsLeft = this->m_bindless ? this->m_bindless->RunSlotsLeft() : 0;
    use.pipelinesWaiting = this->m_pipelines.Waiting();
    use.recordsWritten = this->m_recordsWritten;
    use.origins = this->m_origins;
    return use;
}

} // namespace GxVk
