#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/math/CImVector.h"

// As engine/services/Types.h has it.
struct HTEXTURE__;
using HTEXTURE = HTEXTURE__*;

/**
 * What the world says of each chunk of ground, to who draws it from memory of its own.
 *
 * A chunk has a number as long as it lives. A listener hears "made" with the number and the values, then "gone" with
 * the number alone; nothing of the chunk changes in between. The numbers are small: a new chunk takes the lowest free
 * one, so they are dense from 0 but for those given back and not yet taken again, and a number given back may be
 * taken by the very next chunk. A listener that keeps something for frames in flight keeps it itself.
 *
 * All of it happens on the main thread. While it is being told, a listener must not call Add, Remove or TellAll, nor
 * make the world load or free ground: the values it is reading would be written over.
 */

/** No chunk has this number. */
constexpr uint32_t TERRAIN_NO_CHUNK_NUMBER = 0xFFFFFFFF;
/// The chunks on a side of the map: rows go with the world's x, columns with its y, and both fall as the number grows.
constexpr uint32_t TERRAIN_CHUNKS_PER_MAP_SIDE = 1024;
/// Nine rows of nine corners, with a row of eight centres between two of them.
constexpr uint32_t TERRAIN_NOTICE_HEIGHTS = 9 * 9 + 8 * 8;
/// A notice gives this many layers at most.
constexpr uint32_t TERRAIN_NOTICE_MAX_LAYERS = 8;
/// The weights of a layer and the baked shadow are squares of this many places on a side, a byte a place, a row
/// after the other. Place 0 of row 0 is at the north west corner of the chunk; a row goes along the world's y,
/// towards smaller y, and the rows follow each other towards smaller x.
constexpr uint32_t TERRAIN_SQUARE_SIDE = 64;
constexpr uint32_t TERRAIN_SQUARE_BYTES = TERRAIN_SQUARE_SIDE * TERRAIN_SQUARE_SIDE;

/** How the layers of a chunk are mixed. The same for every chunk of a map. A weight is 0 to 1 here. */
enum class TerrainLayerMix : uint8_t {
    /// Each layer over the ones before it: a map whose files have weights of 4 bits a place. The game's programs
    /// start from the colour of layer 0 and, for each layer after it, do: result += weight * (colour - result).
    Over,
    /// By their weights, layer 0 has what the others leave: a map with weights of a byte and no heights in its
    /// textures. The game's programs give layer 0 the weight 1 - min(1, sum of the others) and add up
    /// weight * colour. The others are not divided by their sum when it is over 1.
    Weights,
    /// By their weights, layer 0 has what the others leave as in Weights, and by the heights of their textures: the
    /// higher layer shows more. The game's programs have no such mix, and how a height counts is not fixed here: the
    /// old drawing mixes such a map as Weights.
    Heights,
};

/** A layer of a chunk. */
struct TerrainChunkLayerValues {
    /// The texture with the colours. It may still be loading. One whose file is not there is a texture of a single
    /// colour, the same the old drawing shows; null only if no texture could be made at all. It lives until the
    /// listener has been told the chunk is gone, or has been removed.
    ///
    /// Its alpha counts only for the shine of the ground: how much of it the layer has. Where the client can draw that
    /// shine, the texture is the file whose name ends in _s, made for it, unless the tile says it has none or names
    /// its textures by number: then it is the file as it is.
    HTEXTURE color = nullptr;
    /// The texture with the heights, in its alpha; null for a layer without, and when its file is not there. It lives
    /// as long as the one above.
    HTEXTURE heights = nullptr;
    /// Both textures repeat 8 / scale times over a side of the chunk. 1 unless the files say otherwise, a power of two
    /// up to 32768; never 0.
    ///
    /// The first coordinate of the texture grows along the columns, towards smaller y; the second along the rows,
    /// towards smaller x. Both are 0 at the north west corner of the map, that of row 0 and column 0, and the texture
    /// goes on from chunk to chunk. At a place of the chunk that is `along` of a side from its north west corner
    /// towards smaller y, and `down` of a side towards smaller x:
    ///
    ///     first = (column + along) * 8 / scale, second = (row + down) * 8 / scale
    ///
    /// Up to a scale of 8 the texture repeats a whole number of times over a chunk, so starting it again at the corner
    /// of each chunk gives the same picture. Above 8 a chunk shows a part of the texture only: a renderer that starts
    /// again at each chunk shows an edge between two of them. It has to add column * 8 / scale to the first
    /// coordinate and row * 8 / scale to the second; what is left of each after its whole repeats is enough.
    float scale = 1.0f;
    /// A height is its texture's * heightScale + heightOffset, as the file has both. 0 and 1 when the file says
    /// nothing, and also when it has numbers but its texture of heights is not there: `heights` is then null and the
    /// height is 1 everywhere.
    float heightScale = 0.0f;
    float heightOffset = 1.0f;
    /// How far the picture is seen to move in a second, in repeats of the texture, along the world's x and y: after t
    /// seconds the second coordinate has movementX * t added, the first movementY * t. Both 0 for a layer that is
    /// still. Each is 0 or, in size, 25 / 48 / (scale * d), where d is 1, 2, 4, 8, 16, 32, 48 or
    /// 64: the speed at which the programs of the old drawing move a layer.
    float movementX = 0.0f;
    float movementY = 0.0f;
    /// It reflects what is around.
    bool reflects = false;
    /// It is not darkened by the light of the place.
    bool overbright = false;
    /// TerrainLayer::FLAGS, as the file has them: the two above and the movement come from here.
    uint32_t flags = 0;
};

/**
 * The values of a chunk, given once, when it is made. All the memory they point to is read during the notice and
 * not after it: it is freed, or the next notice writes over it.
 */
struct TerrainChunkValues {
    /// Small and dense from 0. It may be given again as soon as the chunk is gone.
    uint32_t number = 0;
    /// Where the chunk is on the whole map, each 0 to TERRAIN_CHUNKS_PER_MAP_SIDE - 1. Its north west corner is at
    /// the world's x = (512 - row) * side and y = (512 - column) * side, where side is 100 / 3 yards; the chunk
    /// goes from there towards smaller x and smaller y.
    uint32_t row = 0;
    uint32_t column = 0;
    /// TERRAIN_NOTICE_HEIGHTS heights of the world, in yards, the base of the chunk added, in the order of the file:
    /// from the north west corner, a row of 9 corners along the world's y towards smaller y, then the row of 8
    /// centres behind it, and so on towards smaller x. A height two chunks or two tiles share is given as each
    /// file has it: the two may differ. All 0 for the chunk of a tile that could not be read, which has no layers and
    /// is all holes: its edges are not to be joined to those of its neighbours.
    std::span<const float> heights;
    /// Three signed bytes a height, x, y and z in the world's axes: 127 is a length of one.
    std::span<const int8_t> normals;
    /// TERRAIN_NOTICE_HEIGHTS colours, in the order of the bytes of the file, or none. The light of the ground is
    /// multiplied by twice the colour, so 127 changes nothing, and a chunk without colours is drawn as one that has 127
    /// everywhere. The alpha is not to be read. They are given whenever a file has them, while the old drawing shows
    /// them only on a map whose own file says it has colours (TerrainMap::F_VERTEX_COLORS).
    std::span<const CImVector> colors;
    /// A bit a cell, the one of column 0 and row 0 in the lowest, a row after the other. All set for the chunk of a
    /// tile that could not be read.
    uint64_t holes = 0;
    /// Up to TERRAIN_NOTICE_MAX_LAYERS, in the order of the file, the lowest first: more than the four the old
    /// drawing blends, when the file has more. Of a chunk with more than the most, the first ones. Empty for the
    /// chunk of a tile that could not be read.
    std::span<const TerrainChunkLayerValues> layers;
    TerrainLayerMix mix = TerrainLayerMix::Over;
    /// A square for each layer after the first, in their order: 0 where the layer does not show, 255 where it has
    /// its full weight; all 0 for a layer the file gives no weights. Weights a file gives layer 0 are left out: they
    /// play no part. Empty when the listener was asked for memory and gave none.
    std::span<const uint8_t> weights;
    /// A square: 255 in the light, 0 in the shadow. Empty for a chunk without a baked shadow, for one whose file
    /// says not to draw it, and when the listener was asked for memory and gave none.
    std::span<const uint8_t> bakedShadow;
};

/** Who is told of the chunks. */
class TerrainChunkListener {
    public:
    /**
     * Memory for the squares of the next chunk told: its weights, then its baked shadow. It is written forward and
     * never read, so it may be memory of a graphics card. It has to hold until ChunkMade returns.
     *
     * It is not always asked for: the squares of a chunk that comes into view are made before its notice, and the
     * values then point to them, in memory of the world that holds until ChunkMade returns. It is asked for when a
     * listener is told of chunks that live already: by Add and by TellAll. A listener that needs the squares in memory
     * of its own copies them from the values.
     *
     * The world keeps the squares nowhere after the notice. Where a file has 4 bits a place, they become 0, 17, 34 and
     * so on to 255, and where it leaves the last row and the last column to be copied from the ones before, they
     * are. A tile whose squares are smaller (32, 16 or 8 on a side) has them brought to TERRAIN_SQUARE_SIDE the way
     * a card stretches a texture that does not repeat: each place is the mean of the four nearest of the file, by
     * their distance.
     *
     * @param count    how many squares the chunk has: TERRAIN_NOTICE_MAX_LAYERS at most
     * @return         count * TERRAIN_SQUARE_BYTES bytes at least, or less, most simply none: nothing is then
     *                 expanded, and this chunk is told without its squares. That holds for the chunks memory is asked
     *                 for alone: the others are told with theirs whatever was given before
     */
    virtual std::span<uint8_t> Squares(uint32_t count) = 0;
    /// A chunk was made. Its number is not that of any other living chunk.
    virtual void ChunkMade(const TerrainChunkValues& chunk) = 0;
    /// The chunk is going: nothing of it is freed yet, and its number is free once this returns. Told for every
    /// chunk that was told as made: when the camera leaves it behind, when the map is closed, when the client ends.
    virtual void ChunkGone(uint32_t number) = 0;

    protected:
    ~TerrainChunkListener() = default;
};

namespace TerrainChunkNotices {

/** Starts telling a listener, and tells it at once of every chunk that lives. Adding one twice does nothing. */
void Add(TerrainChunkListener& listener);

/**
 * Stops telling a listener. It hears nothing more, not even the end of the chunks it knows: their textures may go at
 * any time from now on, so it has to drop all it holds.
 */
void Remove(TerrainChunkListener& listener);

/**
 * Tells one listener again of every chunk that lives, as made, in no given order: for one that lost all it was
 * told. No chunk is told as gone first.
 */
void TellAll(TerrainChunkListener& listener);

/**
 * The numbers of the chunks the culling of the frame kept for drawing, in no given order, each once: those in view
 * that nothing hides and that are not all holes. It is whole once the world has culled for the frame, which is
 * before it draws any ground, and holds until it culls again. No chunk comes or goes between the culling and the
 * drawing. Read later than that, it may still have the number of a chunk that is gone, or that number may already be
 * the one of a new chunk the culling never saw. Empty while nobody listens, and for a listener that has just come until
 * the next culling.
 */
std::span<const uint32_t> Visible();

/** How many chunks live. Every number in use is below NumberEnd(), which is never more than lived at once. */
uint32_t Living();
uint32_t NumberEnd();

/** How many times a chunk was told with fewer layers than its file has, since the client started. */
uint32_t ChunksOverMaxLayers();

} // namespace TerrainChunkNotices
