#include "game/world/terrain/TerrainChunkNotices.h"
#include <algorithm>
#include <bit>
#include <vector>
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/world/map/CMap.h"
#include "game/world/map/Types.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/TerrainChunkNumbers.h"
#include "game/world/terrain/TerrainSquares.h"

static_assert(TERRAIN_NOTICE_HEIGHTS == TERRAIN_HEIGHTS_PER_CHUNK);
static_assert(TERRAIN_CHUNKS_PER_MAP_SIDE == TERRAIN_TILES_PER_SIDE * TERRAIN_CHUNKS_PER_SIDE);

bool TerrainChunkNumbers::g_listened;

namespace {

std::vector<TerrainChunkListener*> s_listeners;
/// A bit for each number: set while a chunk has it.
std::vector<uint64_t> s_used;
/// No word before this one has a free number.
size_t s_firstFreeWord;
uint32_t s_living;
uint32_t s_overMaxLayers;
/// The numbers the culling kept. It keeps its memory from one frame to the next.
std::vector<uint32_t> s_view;

/// What a notice points to, written again by the next one.
float s_heights[TERRAIN_HEIGHTS_PER_CHUNK];
TerrainChunkLayerValues s_layers[TERRAIN_NOTICE_MAX_LAYERS];

constexpr uint64_t ALL_USED = ~uint64_t(0);

/// Repeats of a texture at scale 1 that the fastest layer moves by in a second: the programs of the ground add an
/// eighth of the side of a cell, in yards, to coordinates that count repeats. The drawing without programs moves the
/// layers by a whole repeat instead.
constexpr float MOVE_FASTEST = 100.0f / 3.0f / 8.0f / 8.0f;
/// By which a moving layer is slower than the fastest, for each of the speeds a layer may name.
constexpr float MOVE_DIVISOR[8] = { 64.0f, 48.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f };
/// The way the place a pixel reads in the texture goes along the world's x and y, for each of the directions a layer
/// may name. The picture is seen going the other way.
constexpr float MOVE_WAY[8][2] = { { -1.0f, 0.0f }, { -1.0f, 1.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, 0.0f }, { 1.0f, -1.0f }, { 0.0f, -1.0f }, { -1.0f, -1.0f } };

uint32_t TakeNumber() {
    size_t word = s_firstFreeWord;

    while (word < s_used.size() && s_used[word] == ALL_USED) {
        word++;
    }

    if (word == s_used.size()) {
        s_used.push_back(0);
    }

    s_firstFreeWord = word;
    const uint32_t bit = static_cast<uint32_t>(std::countr_one(s_used[word]));
    s_used[word] |= uint64_t(1) << bit;
    s_living++;
    return static_cast<uint32_t>(word) * 64 + bit;
}

void GiveNumberBack(uint32_t number) {
    const size_t word = number >> 6;
    STORM_ASSERT(word < s_used.size() && ((s_used[word] >> (number & 63)) & 1));
    s_used[word] &= ~(uint64_t(1) << (number & 63));
    s_firstFreeWord = std::min(s_firstFreeWord, word);
    s_living--;
}

TerrainLayerMix MapMix() {
    return !CMap::s_map.BigWeights() ? TerrainLayerMix::Over : (CMap::s_map.flags & TerrainMap::F_BLEND_BY_HEIGHT) ? TerrainLayerMix::Heights : TerrainLayerMix::Weights;
}

/** The layers of a chunk that a notice gives. */
std::span<const TerrainLayer> NoticeLayers(const CMapChunk& chunk) {
    const std::span<const TerrainLayer> layers = chunk.tile->Layers(*chunk.data);
    return layers.first(std::min<size_t>(layers.size(), TERRAIN_NOTICE_MAX_LAYERS));
}

/**
 * The values of a chunk but its squares, for its notice. All of them come from here, so that another structure can
 * be filled in its place. The textures of its layers are asked for, should the world not have done so yet.
 */
void FillValues(CMapChunk& chunk, TerrainChunkValues& values) {
    const TerrainTile& tile = *chunk.tile;
    const TerrainChunk& data = *chunk.data;
    CMapArea* const area = static_cast<CMapArea*>(chunk.m_parentLinkList.Head()->ref);

    values.number = chunk.number;
    values.row = static_cast<uint32_t>(chunk.cOffset.y);
    values.column = static_cast<uint32_t>(chunk.cOffset.x);

    for (uint32_t i = 0; i < TERRAIN_HEIGHTS_PER_CHUNK; i++) {
        s_heights[i] = data.baseHeight + chunk.height[i];
    }

    values.heights = s_heights;
    values.normals = std::span<const int8_t>(chunk.normals, TERRAIN_HEIGHTS_PER_CHUNK * 3);
    values.colors = chunk.vertexShading ? std::span<const CImVector>(chunk.vertexShading, TERRAIN_HEIGHTS_PER_CHUNK) : std::span<const CImVector>();
    values.holes = data.holes;

    if (data.layerCount > TERRAIN_NOTICE_MAX_LAYERS && !s_overMaxLayers++) {
        ConsoleWriteA("Ground with more layers than are told to who draws it: %u, the first %u are told", WARNING_COLOR, data.layerCount, TERRAIN_NOTICE_MAX_LAYERS);
    }

    const std::span<const TerrainLayer> layers = NoticeLayers(chunk);

    for (size_t i = 0; i < layers.size(); i++) {
        const TerrainLayer& layer = layers[i];
        const TerrainTexture& texture = tile.textures[layer.texture];
        CMapAreaTexture& color = area->m_textures[layer.texture];
        TerrainChunkLayerValues& out = s_layers[i];

        if (!color.m_texture) {
            area->LoadTerrainTexture(color, static_cast<int32_t>(layer.texture));
        }

        out.color = color.m_texture;
        out.heights = area->HeightTexture(layer.texture);
        out.scale = texture.scale;
        // Without the texture its numbers have nothing to work on, and a scale and offset of 0 would take the layer away.
        out.heightScale = out.heights ? texture.heightScale : 0.0f;
        out.heightOffset = out.heights ? texture.heightOffset : 1.0f;
        out.movementX = 0.0f;
        out.movementY = 0.0f;

        if (layer.flags & TerrainLayer::F_ANIMATED) {
            const float speed = MOVE_FASTEST / (MOVE_DIVISOR[(layer.flags >> TerrainLayer::ANIMATION_SPEED_SHIFT) & TerrainLayer::ANIMATION_SPEED_INDEX_MASK] * texture.scale);
            const float* const way = MOVE_WAY[layer.flags & TerrainLayer::ANIMATION_DIRECTION_MASK];
            out.movementX = -way[0] * speed;
            out.movementY = -way[1] * speed;
        }

        out.reflects = (layer.flags & TerrainLayer::F_REFLECTION) != 0;
        out.overbright = (layer.flags & TerrainLayer::F_OVERBRIGHT) != 0;
        out.flags = layer.flags;
    }

    values.layers = std::span<const TerrainChunkLayerValues>(s_layers, layers.size());
    values.mix = MapMix();
    values.weights = {};
    values.bakedShadow = {};
}

/**
 * Tells a listener of a chunk.
 *
 * @param squares    all the squares of the chunk; null when nobody made them: the listener is then asked for the memory
 */
void Tell(TerrainChunkListener& listener, CMapChunk& chunk, TerrainChunkValues& values, const uint8_t* squares) {
    const size_t weights = static_cast<size_t>(TerrainSquares::WeightCount(*chunk.data)) * TERRAIN_SQUARE_BYTES;
    const uint32_t count = TerrainSquares::Count(*chunk.data);
    values.weights = {};
    values.bakedShadow = {};

    if (count && !squares) {
        const std::span<uint8_t> memory = listener.Squares(count);

        if (memory.size() >= static_cast<size_t>(count) * TERRAIN_SQUARE_BYTES) {
            TerrainSquares::Make(*chunk.tile, *chunk.data, values.mix != TerrainLayerMix::Over, memory.data());
            squares = memory.data();
        }
    }

    if (count && squares) {
        values.weights = std::span<const uint8_t>(squares, weights);

        if (TerrainSquares::HasShadow(*chunk.data)) {
            values.bakedShadow = std::span<const uint8_t>(squares + weights, TERRAIN_SQUARE_BYTES);
        }
    }

    listener.ChunkMade(values);
}

void TellOfLiving(TerrainChunkListener& listener) {
    for (CMapChunk* chunk = CMap::chunkList.Head(); chunk; chunk = CMap::chunkList.Next(chunk)) {
        if (chunk->number != TERRAIN_NO_CHUNK_NUMBER) {
            TerrainChunkValues values;
            FillValues(*chunk, values);
            Tell(listener, *chunk, values, nullptr);
        }
    }
}

} // namespace

void TerrainChunkNumbers::Made(CMapChunk& chunk) {
    STORM_ASSERT(chunk.number == TERRAIN_NO_CHUNK_NUMBER);
    chunk.number = TakeNumber();

    if (!g_listened) {
        return;
    }

    TerrainChunkValues values;
    FillValues(chunk, values);

    CMapArea* const area = static_cast<CMapArea*>(chunk.m_parentLinkList.Head()->ref);
    TerrainSquares::Memory ahead = area->TakeSquares(chunk);
    const uint8_t* const squares = ahead ? ahead.get() : TerrainSquares::FindNow(*chunk.data);

    for (TerrainChunkListener* listener : s_listeners) {
        Tell(*listener, chunk, values, squares);
    }

    TerrainSquares::FreeLater(std::move(ahead));
}

void TerrainChunkNumbers::Gone(CMapChunk& chunk) {
    // A chunk that was never whole is purged without ever having been made.
    if (chunk.number == TERRAIN_NO_CHUNK_NUMBER) {
        return;
    }

    for (TerrainChunkListener* listener : s_listeners) {
        listener->ChunkGone(chunk.number);
    }

    GiveNumberBack(chunk.number);
    chunk.number = TERRAIN_NO_CHUNK_NUMBER;
}

void TerrainChunkNumbers::StartView() {
    s_view.clear();
}

void TerrainChunkNumbers::AddToView(uint32_t number) {
    s_view.push_back(number);
}

void TerrainChunkNotices::Add(TerrainChunkListener& listener) {
    if (std::find(s_listeners.begin(), s_listeners.end(), &listener) != s_listeners.end()) {
        return;
    }

    s_listeners.push_back(&listener);
    TerrainChunkNumbers::g_listened = true;
    TellOfLiving(listener);
}

void TerrainChunkNotices::Remove(TerrainChunkListener& listener) {
    std::erase(s_listeners, &listener);
    TerrainChunkNumbers::g_listened = !s_listeners.empty();

    if (s_listeners.empty()) {
        // What was kept for the listeners goes with the last of them.
        std::vector<uint32_t>().swap(s_view);

        for (CMapBaseObjLink* link = CMap::areaLinkList.Head(); link; link = CMap::areaLinkList.Next(link)) {
            static_cast<CMapArea*>(link->owner)->DropSquares();
        }

        TerrainSquares::Close();
    }
}

void TerrainChunkNotices::TellAll(TerrainChunkListener& listener) {
    if (std::find(s_listeners.begin(), s_listeners.end(), &listener) != s_listeners.end()) {
        TellOfLiving(listener);
    }
}

std::span<const uint32_t> TerrainChunkNotices::Visible() {
    return s_view;
}

uint32_t TerrainChunkNotices::Living() {
    return s_living;
}

uint32_t TerrainChunkNotices::NumberEnd() {
    for (size_t word = s_used.size(); word > 0; word--) {
        if (s_used[word - 1]) {
            return static_cast<uint32_t>(word) * 64 - static_cast<uint32_t>(std::countl_zero(s_used[word - 1]));
        }
    }

    return 0;
}

uint32_t TerrainChunkNotices::ChunksOverMaxLayers() {
    return s_overMaxLayers;
}
