#pragma once

#include <array>
#include <atomic>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include "game/world/terrain/TerrainData.h"

/**
 * The squares of the chunks: what a notice of a chunk (TerrainChunkNotices.h) gives of the weights of its layers and of
 * its baked shadow, a byte a place. A tile keeps both as its file has them. The squares are made from that for the notice
 * and nothing keeps them after it.
 *
 * Making them is nearly all a notice costs, so it is done ahead, off the main thread:
 * - those of a tile that is being read, on the thread that reads it, for the chunks the view already covers;
 * - those of the chunks the view is about to cover, on a job thread, each time the view moves by a chunk;
 * - what is missing all the same when chunks are made, by the loops of the frame (Jobs.h).
 *
 * Only chunks that do not live have squares here: those around the edge of the view and, while a tile comes in, all
 * those of it in view. The notice takes them away.
 */
namespace TerrainSquares {

/// How far from the view chunks have their squares made ahead, in chunks. The view moves by two at a time, so all it
/// covers next is there.
constexpr int32_t AHEAD = 2;

/** The squares of the weights: one for each layer a notice gives, but the first. */
uint32_t WeightCount(const TerrainChunk& chunk);
bool HasShadow(const TerrainChunk& chunk);
/** All the squares of a chunk: those of its weights, then its shadow. */
uint32_t Count(const TerrainChunk& chunk);

/**
 * Makes the squares of a chunk, one after the other. On any thread: it touches nothing but its arguments.
 *
 * @param bigWeights    the map's weights are a byte a place: TerrainMap::BigWeights
 * @param to            Count(chunk) * TERRAIN_SQUARE_BYTES bytes, written forward and never read
 */
void Make(const TerrainTile& tile, const TerrainChunk& chunk, bool bigWeights, uint8_t* to);

/**
 * Makes the squares of some chunks of a tile that are about to be made, with the loops of the frame. FindNow then has
 * them until EndNow, or the next MakeNow. The memory is used again each time. On the main thread, like all the
 * functions below but where another is named.
 *
 * @param chunks    their places in the tile, MOST_AT_ONCE at most
 */
void MakeNow(const TerrainTile& tile, std::span<const uint32_t> chunks, bool bigWeights);
constexpr uint32_t MOST_AT_ONCE = 16;
const uint8_t* FindNow(const TerrainChunk& chunk);
void EndNow();

/// The squares of one chunk.
using Memory = std::shared_ptr<uint8_t[]>;

/** Keeps memory that is no longer needed until Free gives all of it to a job thread to free: a frame has no time for it. */
void FreeLater(std::shared_ptr<const void> memory);
void Free();

/** Frees at once all the memory kept here from one frame to the next. */
void Close();

/** The bytes of all the squares made ahead that no notice has taken yet, and the most there may be. */
size_t AheadBytes();
constexpr size_t MOST_AHEAD_BYTES = size_t(32) * 1024 * 1024;

/**
 * The most chunks one call of Ahead::Make has ended while its tile was gone: never more than 1, the one it was at. For a
 * check. From any thread.
 */
uint32_t MostMadeAfterDrop();

/** Some of the chunks of a tile, by their place in it. */
using ChunkSet = std::bitset<TERRAIN_CHUNKS_PER_TILE>;

/**
 * The squares made ahead of the chunks of one tile.
 *
 * Make runs on another thread than the main one, and who runs it holds this and the tile, so the area may go in the
 * middle of it: it says so with Abandon and leaves. Ask is for who made this, before any other thread has it, then for
 * the main thread like all the rest, and none of it waits.
 */
class Ahead {
    public:
    Ahead(std::shared_ptr<const TerrainTile> tile, bool bigWeights);
    ~Ahead();
    Ahead(const Ahead&) = delete;
    Ahead& operator=(const Ahead&) = delete;

    /** Notes that the squares of these chunks are to be made. The ones that have none and are not asked for already. */
    ChunkSet Ask(const ChunkSet& chunks);

    /**
     * Makes the squares Ask noted, but for those that were taken since. It leaves the rest missing once the squares made
     * ahead have all the memory they may have, and when the main thread waits for a file: the frame then makes what it
     * needs with its loops.
     *
     * @param dropped    set by the main thread when the tile goes before it has this: it then ends after the chunk it
     *                   is at. May be null
     */
    void Make(const ChunkSet& asked, const std::atomic<bool>* dropped);

    bool IsReady(uint32_t chunk) const;

    /** Takes the squares of a chunk away; null when they are not there. They are then no longer asked for. */
    Memory Take(uint32_t chunk);

    /** Nothing here is needed any more. */
    void Abandon();

    private:
    enum STATE : uint8_t {
        STATE_MISSING,
        STATE_ASKED,
        STATE_MAKING,
        /// Being made, and no longer needed: who makes them throws them away.
        STATE_UNWANTED,
        STATE_READY,
    };

    std::shared_ptr<const TerrainTile> m_tile;
    bool m_bigWeights;
    std::atomic<bool> m_abandoned = false;
    std::array<std::atomic<uint8_t>, TERRAIN_CHUNKS_PER_TILE> m_states = {};
    /// Written by who makes them while the state is STATE_MAKING, by the main thread once it is STATE_READY.
    std::array<Memory, TERRAIN_CHUNKS_PER_TILE> m_squares;
};

} // namespace TerrainSquares
