#include "game/world/terrain/TerrainSquares.h"
#include <algorithm>
#include <cstring>
#include <emmintrin.h>
#include <utility>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/JobThreads.h"
#include "engine/storm/storm.h"
#include "game/world/terrain/TerrainChunkNotices.h"

namespace {

std::atomic<size_t> s_aheadBytes;
/// See TerrainSquares::MostMadeAfterDrop.
std::atomic<uint32_t> s_mostMadeAfterDrop;
/// What FreeLater was given since the last Free.
std::vector<std::shared_ptr<const void>> s_toFree;

/// The chunks of the last MakeNow, each with its squares in the memory below.
std::array<std::pair<const TerrainChunk*, uint8_t*>, TerrainSquares::MOST_AT_ONCE> s_now;
uint32_t s_nowCount;
std::unique_ptr<uint8_t[]> s_nowMemory;
size_t s_nowBytes;

constexpr uint32_t VECTOR = sizeof(__m128i);
/// A row of the largest square and the bytes past its end that whole vectors may write.
constexpr uint32_t ROW_BYTES = TERRAIN_SQUARE_SIDE + VECTOR;
/// The largest side of a square that has to be stretched.
constexpr uint32_t SMALL_SIDE = TERRAIN_SQUARE_SIDE / 2;

static_assert(TERRAIN_NOTICE_MAX_LAYERS >= 1);

/** For each byte of a baked shadow its eight places, the lowest bit first: 255 in the light, 0 in the shadow. */
constexpr std::array<std::array<uint8_t, 8>, 256> MakeShadowPlaces() {
    std::array<std::array<uint8_t, 8>, 256> places = {};

    for (uint32_t bits = 0; bits < 256; bits++) {
        for (uint32_t place = 0; place < 8; place++) {
            places[bits][place] = ((bits >> place) & 1) ? 0x00 : 0xFF;
        }
    }

    return places;
}

constexpr std::array<std::array<uint8_t, 8>, 256> SHADOW_PLACES = MakeShadowPlaces();

__m128i LoadVector(const uint8_t* from) {
    __m128i vector;
    memcpy(&vector, from, sizeof(vector));
    return vector;
}

void StoreVector(uint8_t* to, __m128i vector) {
    memcpy(to, &vector, sizeof(vector));
}

/**
 * Writes one row of weights of a byte a place that the file packs in runs, and passes it.
 *
 * A run may be longer than what is left of the row: the row keeps the part that fits and the run is passed whole,
 * so that the next row starts after it.
 *
 * @param end    the end of the weights of the tile: nothing is read from there on
 * @param out    ROW_BYTES bytes
 */
const uint8_t* ReadPackedRow(const uint8_t* in, const uint8_t* end, uint8_t* out, uint32_t side) {
    uint32_t at = 0;

    while (at < side) {
        const uint8_t head = *in++;
        const uint32_t run = head & 0x7F;
        const uint32_t kept = std::min(run, side - at);

        // Most runs are of a few places: a vector or two at a time costs less than a call.
        if (head & 0x80) {
            const __m128i value = _mm_set1_epi8(static_cast<char>(*in++));

            for (uint32_t i = 0; i < kept; i += VECTOR) {
                StoreVector(out + at + i, value);
            }
        } else {
            if (static_cast<size_t>(end - in) >= static_cast<size_t>(kept) + VECTOR) {
                for (uint32_t i = 0; i < kept; i += VECTOR) {
                    StoreVector(out + at + i, LoadVector(in + i));
                }
            } else {
                memcpy(out + at, in, kept);
            }

            in += run;
        }

        at += run;
    }

    return in;
}

/** Writes one row of weights of four bits a place, the lower four first: 0 to 15 become 0 to 255. */
void ReadHalfByteRow(const uint8_t* in, uint8_t* out, uint32_t side) {
    uint32_t x = 0;

    for (; x + 2 * VECTOR <= side; x += 2 * VECTOR) {
        const __m128i both = LoadVector(in + (x >> 1));
        const __m128i low = _mm_and_si128(both, _mm_set1_epi8(0x0F));
        const __m128i high = _mm_and_si128(both, _mm_set1_epi8(static_cast<char>(0xF0)));
        // Times 17 is the four bits twice in the byte.
        const __m128i first = _mm_or_si128(low, _mm_slli_epi16(low, 4));
        const __m128i second = _mm_or_si128(high, _mm_srli_epi16(high, 4));
        StoreVector(out + x, _mm_unpacklo_epi8(first, second));
        StoreVector(out + x + VECTOR, _mm_unpackhi_epi8(first, second));
    }

    for (; x < side; x++) {
        out[x] = static_cast<uint8_t>(((in[x >> 1] >> ((x & 1) * 4)) & 0xF) * 17);
    }
}

/**
 * Writes the square of a layer, side places on a side.
 *
 * On a map with weights of four bits, a chunk that does not say its weights are complete has one row and one column
 * less: its last ones are those before them again.
 */
void ReadWeights(const TerrainTile& tile, const TerrainChunk& chunk, const TerrainLayer& layer, bool bigWeights, uint32_t side, uint8_t* to) {
    if (!(layer.flags & TerrainLayer::F_HAS_WEIGHTS)) {
        memset(to, 0, static_cast<size_t>(side) * side);
        return;
    }

    const uint8_t* in = tile.weights.data() + layer.weights;

    if (bigWeights && !(layer.flags & TerrainLayer::F_WEIGHTS_PACKED)) {
        memcpy(to, in, static_cast<size_t>(side) * side);
        return;
    }

    const uint8_t* const end = tile.weights.data() + tile.weights.size();
    const bool complete = bigWeights || (chunk.flags & TerrainChunk::F_WEIGHTS_COMPLETE) != 0;
    uint8_t row[ROW_BYTES];

    for (uint32_t y = 0; y < side; y++) {
        if (bigWeights) {
            in = ReadPackedRow(in, end, row, side);
        } else if (complete || y < side - 1) {
            ReadHalfByteRow(in, row, side);
            in += side >> 1;

            if (!complete) {
                row[side - 1] = row[side - 2];
            }
        }

        memcpy(to + static_cast<size_t>(y) * side, row, side);
    }
}

/** Writes the baked shadow, 255 in the light and 0 in the shadow, side places on a side. */
void ReadShadow(const TerrainTile& tile, const TerrainChunk& chunk, bool bigWeights, uint32_t side, uint8_t* to) {
    const uint8_t* in = tile.shadows.data() + chunk.shadows;
    // As for the weights of four bits, on the maps that have those.
    const bool complete = bigWeights || (chunk.flags & TerrainChunk::F_WEIGHTS_COMPLETE) != 0;
    uint8_t row[ROW_BYTES];

    for (uint32_t y = 0; y < side; y++) {
        if (complete || y < side - 1) {
            for (uint32_t x = 0; x < side; x += 8) {
                memcpy(row + x, SHADOW_PLACES[in[x >> 3]].data(), 8);
            }

            in += side >> 3;

            if (!complete) {
                row[side - 1] = row[side - 2];
            }
        }

        memcpy(to + static_cast<size_t>(y) * side, row, side);
    }
}

/**
 * Writes a smaller square as one of TERRAIN_SQUARE_SIDE, the way a card stretches a texture that does not repeat: the
 * middles of the places at the edges stay at the edges' places, and between two middles the values go from one to the
 * other.
 */
void Stretch(const uint8_t* from, uint32_t side, uint8_t* to) {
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
        const uint8_t* const above = from + static_cast<size_t>(first[y]) * side;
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

} // namespace

uint32_t TerrainSquares::WeightCount(const TerrainChunk& chunk) {
    return chunk.layerCount ? std::min(chunk.layerCount, TERRAIN_NOTICE_MAX_LAYERS) - 1 : 0;
}

bool TerrainSquares::HasShadow(const TerrainChunk& chunk) {
    return chunk.shadows != TerrainChunk::NONE && (chunk.flags & TerrainChunk::F_SHADOWS);
}

uint32_t TerrainSquares::Count(const TerrainChunk& chunk) {
    return TerrainSquares::WeightCount(chunk) + (TerrainSquares::HasShadow(chunk) ? 1 : 0);
}

void TerrainSquares::Make(const TerrainTile& tile, const TerrainChunk& chunk, bool bigWeights, uint8_t* to) {
    const std::span<const TerrainLayer> layers = tile.Layers(chunk);
    const uint32_t weights = TerrainSquares::WeightCount(chunk);
    const uint32_t count = TerrainSquares::Count(chunk);
    const uint32_t side = TERRAIN_SQUARE_SIDE >> tile.weightsShift;
    uint8_t small[SMALL_SIDE * SMALL_SIDE];

    for (uint32_t i = 0; i < count; i++, to += TERRAIN_SQUARE_BYTES) {
        uint8_t* const square = side == TERRAIN_SQUARE_SIDE ? to : small;

        if (i < weights) {
            ReadWeights(tile, chunk, layers[i + 1], bigWeights, side, square);
        } else {
            ReadShadow(tile, chunk, bigWeights, side, square);
        }

        if (square != to) {
            Stretch(small, side, to);
        }
    }
}

void TerrainSquares::MakeNow(const TerrainTile& tile, std::span<const uint32_t> chunks, bool bigWeights) {
    /// A chunk takes some microseconds.
    constexpr uint32_t CHUNKS_PER_BLOCK = 2;
    STORM_ASSERT(chunks.size() <= MOST_AT_ONCE);
    size_t bytes = 0;

    for (const uint32_t chunk : chunks) {
        bytes += TerrainSquares::Count(tile.chunks[chunk]) * static_cast<size_t>(TERRAIN_SQUARE_BYTES);
    }

    if (bytes > s_nowBytes) {
        s_nowMemory.reset();
        s_nowMemory = std::make_unique_for_overwrite<uint8_t[]>(bytes);
        s_nowBytes = bytes;
    }

    uint8_t* to = s_nowMemory.get();
    s_nowCount = 0;

    for (const uint32_t chunk : chunks) {
        const TerrainChunk& data = tile.chunks[chunk];
        s_now[s_nowCount++] = { &data, to };
        to += TerrainSquares::Count(data) * static_cast<size_t>(TERRAIN_SQUARE_BYTES);
    }

    Jobs::For(s_nowCount, CHUNKS_PER_BLOCK, [&](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            TerrainSquares::Make(tile, *s_now[i].first, bigWeights, s_now[i].second);
        }
    });
}

const uint8_t* TerrainSquares::FindNow(const TerrainChunk& chunk) {
    for (uint32_t i = 0; i < s_nowCount; i++) {
        if (s_now[i].first == &chunk) {
            return s_now[i].second;
        }
    }

    return nullptr;
}

void TerrainSquares::EndNow() {
    s_nowCount = 0;
}

void TerrainSquares::Close() {
    s_nowCount = 0;
    s_nowBytes = 0;
    s_nowMemory.reset();
    std::vector<std::shared_ptr<const void>>().swap(s_toFree);
}

void TerrainSquares::FreeLater(std::shared_ptr<const void> memory) {
    if (memory) {
        s_toFree.push_back(std::move(memory));
    }
}

void TerrainSquares::Free() {
    if (s_toFree.empty()) {
        return;
    }

    JobThreads::Run([memory = std::exchange(s_toFree, {})]() mutable { memory.clear(); });
}

size_t TerrainSquares::AheadBytes() {
    return s_aheadBytes.load(std::memory_order_relaxed);
}

uint32_t TerrainSquares::MostMadeAfterDrop() {
    return s_mostMadeAfterDrop.load(std::memory_order_relaxed);
}

TerrainSquares::Ahead::Ahead(std::shared_ptr<const TerrainTile> tile, bool bigWeights)
    : m_tile(std::move(tile))
    , m_bigWeights(bigWeights) {
}

TerrainSquares::Ahead::~Ahead() {
    size_t bytes = 0;

    for (uint32_t chunk = 0; chunk < TERRAIN_CHUNKS_PER_TILE; chunk++) {
        if (m_squares[chunk]) {
            bytes += TerrainSquares::Count(m_tile->chunks[chunk]) * static_cast<size_t>(TERRAIN_SQUARE_BYTES);
        }
    }

    s_aheadBytes.fetch_sub(bytes, std::memory_order_relaxed);
}

TerrainSquares::ChunkSet TerrainSquares::Ahead::Ask(const ChunkSet& chunks) {
    ChunkSet asked;

    for (uint32_t chunk = 0; chunk < TERRAIN_CHUNKS_PER_TILE; chunk++) {
        uint8_t state = STATE_MISSING;
        asked[chunk] = chunks[chunk] && TerrainSquares::Count(m_tile->chunks[chunk]) && m_states[chunk].compare_exchange_strong(state, STATE_ASKED, std::memory_order_acq_rel, std::memory_order_relaxed);
    }

    return asked;
}

void TerrainSquares::Ahead::Make(const ChunkSet& asked, const std::atomic<bool>* dropped) {
    const auto isGone = [this, dropped] { return m_abandoned.load(std::memory_order_relaxed) || (dropped && dropped->load(std::memory_order_relaxed)); };
    uint32_t madeAfterDrop = 0;
    bool stop = false;

    for (uint32_t chunk = 0; chunk < TERRAIN_CHUNKS_PER_TILE; chunk++) {
        if (!asked[chunk]) {
            continue;
        }

        stop = stop || isGone() || AsyncFileReadIsWaiting();
        uint8_t state = STATE_ASKED;

        // It may have been made with the frame's loops since, or be far from the view by now.
        if (!m_states[chunk].compare_exchange_strong(state, stop ? STATE_MISSING : STATE_MAKING, std::memory_order_acq_rel, std::memory_order_relaxed) || stop) {
            continue;
        }

        const TerrainChunk& data = m_tile->chunks[chunk];
        const size_t bytes = TerrainSquares::Count(data) * static_cast<size_t>(TERRAIN_SQUARE_BYTES);

        if (s_aheadBytes.fetch_add(bytes, std::memory_order_relaxed) + bytes > MOST_AHEAD_BYTES) {
            s_aheadBytes.fetch_sub(bytes, std::memory_order_relaxed);
            m_states[chunk].store(STATE_MISSING, std::memory_order_release);
            stop = true;
            continue;
        }

        Memory memory = std::make_shared_for_overwrite<uint8_t[]>(bytes);
        TerrainSquares::Make(*m_tile, data, m_bigWeights, memory.get());
        madeAfterDrop += isGone();
        m_squares[chunk] = std::move(memory);
        state = STATE_MAKING;

        if (!m_states[chunk].compare_exchange_strong(state, STATE_READY, std::memory_order_release, std::memory_order_relaxed)) {
            m_squares[chunk].reset();
            s_aheadBytes.fetch_sub(bytes, std::memory_order_relaxed);
            m_states[chunk].store(STATE_MISSING, std::memory_order_release);
        }
    }

    uint32_t most = s_mostMadeAfterDrop.load(std::memory_order_relaxed);

    while (madeAfterDrop > most && !s_mostMadeAfterDrop.compare_exchange_weak(most, madeAfterDrop, std::memory_order_relaxed)) {
    }
}

bool TerrainSquares::Ahead::IsReady(uint32_t chunk) const {
    return m_states[chunk].load(std::memory_order_relaxed) == STATE_READY;
}

TerrainSquares::Memory TerrainSquares::Ahead::Take(uint32_t chunk) {
    uint8_t state = m_states[chunk].load(std::memory_order_acquire);

    // Who makes them is told that they are not wanted, unless it went on meanwhile.
    while (state == STATE_ASKED || state == STATE_MAKING) {
        if (m_states[chunk].compare_exchange_weak(state, state == STATE_ASKED ? STATE_MISSING : STATE_UNWANTED, std::memory_order_acq_rel, std::memory_order_acquire)) {
            return nullptr;
        }
    }

    if (state != STATE_READY) {
        return nullptr;
    }

    Memory memory = std::move(m_squares[chunk]);
    s_aheadBytes.fetch_sub(TerrainSquares::Count(m_tile->chunks[chunk]) * static_cast<size_t>(TERRAIN_SQUARE_BYTES), std::memory_order_relaxed);
    m_states[chunk].store(STATE_MISSING, std::memory_order_release);
    return memory;
}

void TerrainSquares::Ahead::Abandon() {
    m_abandoned.store(true, std::memory_order_relaxed);
}
