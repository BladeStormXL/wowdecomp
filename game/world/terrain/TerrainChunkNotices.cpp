#include "game/world/terrain/TerrainChunkNotices.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <vector>
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/world/map/CMap.h"
#include "game/world/map/Types.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/TerrainChunkNumbers.h"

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
/// A square as the file has it, before it is copied over to the listener's memory.
uint8_t s_square[TERRAIN_SQUARE_BYTES];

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

bool HasBakedShadow(const CMapChunk& chunk) {
    return chunk.shadowMap && (chunk.data->flags & TerrainChunk::F_SHADOWS);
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
 * Writes one row of weights of a byte a place that the file packs in runs, and passes it.
 *
 * A run may be longer than what is left of the row: the row keeps the part that fits and the run is passed whole,
 * so that the next row starts after it.
 */
const uint8_t* ExpandPackedRow(const uint8_t* in, uint8_t* out, uint32_t side) {
    uint32_t at = 0;

    while (at < side) {
        const uint8_t head = *in++;
        const uint32_t run = head & 0x7F;
        const uint32_t kept = std::min(run, side - at);

        if (head & 0x80) {
            memset(out + at, *in++, kept);
        } else {
            memcpy(out + at, in, kept);
            in += run;
        }

        at += run;
    }

    return in;
}

/** The weights of a layer as its file has them, a byte a place, side * side of them, into s_square. */
void ReadWeights(const CMapChunk& chunk, const TerrainLayer& layer, uint32_t side, TerrainLayerMix mix) {
    if (!(layer.flags & TerrainLayer::F_HAS_WEIGHTS)) {
        memset(s_square, 0, static_cast<size_t>(side) * side);
        return;
    }

    const uint8_t* in = chunk.Weights(layer);

    if (mix != TerrainLayerMix::Over) {
        for (uint32_t y = 0; y < side; y++) {
            if (layer.flags & TerrainLayer::F_WEIGHTS_PACKED) {
                in = ExpandPackedRow(in, s_square + static_cast<size_t>(y) * side, side);
            } else {
                memcpy(s_square + static_cast<size_t>(y) * side, in, side);
                in += side;
            }
        }

        return;
    }

    // Four bits a place, the lower four first. A chunk that does not say its weights are complete has one row and
    // one column less: its last ones are those before them again.
    const bool complete = (chunk.data->flags & TerrainChunk::F_WEIGHTS_COMPLETE) != 0;
    const uint32_t own = complete ? side : side - 1;

    for (uint32_t y = 0; y < side; y++) {
        uint8_t* const row = s_square + static_cast<size_t>(y) * side;

        if (y >= own) {
            memcpy(row, row - side, side);
            continue;
        }

        for (uint32_t x = 0; x < own; x++) {
            row[x] = static_cast<uint8_t>(((in[x >> 1] >> ((x & 1) * 4)) & 0xF) * 17);
        }

        if (!complete) {
            row[side - 1] = row[side - 2];
        }

        in += side >> 1;
    }
}

/** The baked shadow as its file has it, 255 in the light and 0 in the shadow, side * side places, into s_square. */
void ReadShadow(const CMapChunk& chunk, uint32_t side, TerrainLayerMix mix) {
    const uint8_t* in = chunk.shadowMap;
    // As for the weights of four bits, on the maps that have those.
    const bool complete = mix != TerrainLayerMix::Over || (chunk.data->flags & TerrainChunk::F_WEIGHTS_COMPLETE) != 0;
    const uint32_t own = complete ? side : side - 1;

    for (uint32_t y = 0; y < side; y++) {
        uint8_t* const row = s_square + static_cast<size_t>(y) * side;

        if (y >= own) {
            memcpy(row, row - side, side);
            continue;
        }

        for (uint32_t x = 0; x < own; x++) {
            row[x] = ((in[x >> 3] >> (x & 7)) & 1) ? 0x00 : 0xFF;
        }

        if (!complete) {
            row[side - 1] = row[side - 2];
        }

        in += side >> 3;
    }
}

/**
 * Copies s_square, which has side places on a side, over to a square of TERRAIN_SQUARE_SIDE: forward, a row at a
 * time, never reading what it wrote. A smaller square is stretched as a card stretches a texture that does not
 * repeat: the middles of the places at the edges stay at the edges' places, and between two middles the values go
 * from one to the other.
 */
void WriteSquare(uint32_t side, uint8_t* to) {
    if (side == TERRAIN_SQUARE_SIDE) {
        memcpy(to, s_square, TERRAIN_SQUARE_BYTES);
        return;
    }

    const uint32_t factor = TERRAIN_SQUARE_SIDE / side;
    const uint32_t whole = 2 * factor;
    // For each place of the large square: the first of the two places of the small one it lies between, and how
    // far it is towards the second, in parts of whole.
    uint32_t first[TERRAIN_SQUARE_SIDE];
    uint32_t towards[TERRAIN_SQUARE_SIDE];

    for (uint32_t i = 0; i < TERRAIN_SQUARE_SIDE; i++) {
        const uint32_t twice = 2 * i + 1;
        first[i] = twice <= factor ? 0 : std::min((twice - factor) / whole, side - 1);
        towards[i] = twice <= factor || first[i] == side - 1 ? 0 : (twice - factor) % whole;
    }

    uint8_t row[TERRAIN_SQUARE_SIDE];

    for (uint32_t y = 0; y < TERRAIN_SQUARE_SIDE; y++) {
        const uint8_t* const above = s_square + static_cast<size_t>(first[y]) * side;
        const uint8_t* const below = above + (towards[y] ? side : 0);

        for (uint32_t x = 0; x < TERRAIN_SQUARE_SIDE; x++) {
            const uint32_t next = first[x] + (towards[x] ? 1 : 0);
            const uint32_t top = above[first[x]] * (whole - towards[x]) + above[next] * towards[x];
            const uint32_t bottom = below[first[x]] * (whole - towards[x]) + below[next] * towards[x];
            row[x] = static_cast<uint8_t>((top * (whole - towards[y]) + bottom * towards[y] + whole * whole / 2) / (whole * whole));
        }

        memcpy(to + static_cast<size_t>(y) * TERRAIN_SQUARE_SIDE, row, TERRAIN_SQUARE_SIDE);
    }
}

/** Asks a listener for the memory of the squares of a chunk, fills it, and tells the listener of the chunk. */
void Tell(TerrainChunkListener& listener, CMapChunk& chunk, TerrainChunkValues& values) {
    const std::span<const TerrainLayer> layers = NoticeLayers(chunk);
    const uint32_t weights = layers.empty() ? 0 : static_cast<uint32_t>(layers.size()) - 1;
    const bool shadow = HasBakedShadow(chunk);
    const uint32_t count = weights + (shadow ? 1 : 0);
    values.weights = {};
    values.bakedShadow = {};

    if (count) {
        const std::span<uint8_t> memory = listener.Squares(count);

        if (memory.size() >= static_cast<size_t>(count) * TERRAIN_SQUARE_BYTES) {
            const uint32_t side = TERRAIN_SQUARE_SIDE >> chunk.tile->weightsShift;

            for (uint32_t i = 0; i < weights; i++) {
                ReadWeights(chunk, layers[i + 1], side, values.mix);
                WriteSquare(side, memory.data() + static_cast<size_t>(i) * TERRAIN_SQUARE_BYTES);
            }

            values.weights = memory.first(static_cast<size_t>(weights) * TERRAIN_SQUARE_BYTES);

            if (shadow) {
                ReadShadow(chunk, side, values.mix);
                WriteSquare(side, memory.data() + static_cast<size_t>(weights) * TERRAIN_SQUARE_BYTES);
                values.bakedShadow = memory.subspan(static_cast<size_t>(weights) * TERRAIN_SQUARE_BYTES, TERRAIN_SQUARE_BYTES);
            }
        }
    }

    listener.ChunkMade(values);
}

void TellOfLiving(TerrainChunkListener& listener) {
    for (CMapChunk* chunk = CMap::chunkList.Head(); chunk; chunk = CMap::chunkList.Next(chunk)) {
        if (chunk->number != TERRAIN_NO_CHUNK_NUMBER) {
            TerrainChunkValues values;
            FillValues(*chunk, values);
            Tell(listener, *chunk, values);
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

    for (TerrainChunkListener* listener : s_listeners) {
        Tell(*listener, chunk, values);
    }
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
