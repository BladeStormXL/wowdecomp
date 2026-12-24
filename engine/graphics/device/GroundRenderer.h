#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"

// As engine/services/Types.h has it, which brings the whole client along.
struct HTEXTURE__;
using HTEXTURE = HTEXTURE__*;
class CGxTex;

/// The chunks on a side of the map: rows go with the world's x, columns with its y, and both fall as the number grows.
constexpr uint32_t GROUND_CHUNKS_PER_MAP_SIDE = 1024;
constexpr uint32_t GROUND_CHUNKS_PER_TILE_SIDE = 16;
/// Nine rows of nine corners, with a row of eight centres between two of them.
constexpr uint32_t GROUND_HEIGHTS = 9 * 9 + 8 * 8;
constexpr uint32_t GROUND_MAX_LAYERS = 8;
/// The weights of a layer and the baked shadow are squares of this many places on a side, a byte a place, a row after the other.
constexpr uint32_t GROUND_SQUARE_SIDE = 64;
constexpr uint32_t GROUND_SQUARE_BYTES = GROUND_SQUARE_SIDE * GROUND_SQUARE_SIDE;

/** How the layers of a chunk are mixed. */
enum class GroundMix : uint8_t {
    /// Each layer over the ones before it.
    Over,
    /// By their weights: layer 0 has what the others leave.
    Weights,
    /// By their weights times the heights of their pictures.
    Heights,
};

/** A layer of a chunk. */
struct GroundLayer {
    /// It may still be loading: the chunk is drawn once all its pictures are there.
    HTEXTURE color = nullptr;
    /// Null for a layer without heights.
    HTEXTURE heights = nullptr;
    /// The picture repeats 8 / scale times over the chunk.
    float scale = 1.0f;
    /// A height is its picture's * heightScale + heightOffset.
    float heightScale = 0.0f;
    float heightOffset = 1.0f;
    /// How far the picture moves in a second, in repeats, along the world's x and y. Zero for a layer that is still.
    float movementX = 0.0f;
    float movementY = 0.0f;
    /// It reflects what is around.
    bool reflects = false;
    /// It is not darkened by the light of the place.
    bool overbright = false;
};

/**
 * What the world says of a chunk of ground when it is made. All the memory it points to is the caller's, and read during the
 * call alone; the textures have to live until the chunk is gone.
 */
struct GroundChunk {
    /// Small and dense from 0. It may be given again as soon as the chunk is gone.
    uint32_t number = 0;
    /// On the whole map, 0 to GROUND_CHUNKS_PER_MAP_SIDE - 1.
    uint32_t row = 0;
    uint32_t column = 0;
    /// GROUND_HEIGHTS heights of the world, as the file has them: what chunks share is made equal here.
    std::span<const float> heights;
    /// Three signed bytes a height: 127 is a length of one.
    std::span<const int8_t> normals;
    /// GROUND_HEIGHTS colours, or none.
    std::span<const CImVector> colors;
    /// A bit a cell, the one of column 0 and row 0 in the lowest, a row after the other.
    uint64_t holes = 0;
    /// Up to GROUND_MAX_LAYERS, in the order of the file. A chunk without any is not drawn here.
    std::span<const GroundLayer> layers;
    GroundMix mix = GroundMix::Heights;
    /// A square for each layer after the first: 255 where the layer has its full weight.
    std::span<const uint8_t> weights;
    /// A square, or nothing: 255 in the light, 0 in the shadow.
    std::span<const uint8_t> bakedShadow;
};

/** A picture of the ground. */
struct GroundView {
    /// From WorldRenderer::AddView and AddLight, for this frame.
    uint32_t view = 0;
    uint32_t light = 0;
    /// What the records of the view and of the light are relative to, in the world.
    C3Vector origin = { 0.0f, 0.0f, 0.0f };
    /// In the world.
    C3Vector camera = { 0.0f, 0.0f, 0.0f };
    /// In seconds, for the layers that move.
    double time = 0.0;
    /// Of the target. All views of a frame have one size.
    uint32_t width = 0;
    uint32_t height = 0;
};

/**
 * Draws the ground of the newer maps from what it keeps on the card for each chunk. The world says when a chunk is made and when it is
 * gone; nothing of a chunk changes in between. All of it is for the main thread.
 */
class GroundRenderer {
    public:
    /// The texture of the device behind one of the client. It is asked for the pictures of a chunk once a view has shown it, then in every
    /// frame, and starts what a first use starts. Null while there is none.
    using FindTexture = CGxTex* (*)(HTEXTURE texture);

    /// Once, before the first chunk.
    virtual void SetTextures(FindTexture find) = 0;
    /**
     * Memory for the squares of the next chunk: its weights, then its baked shadow. It may be written in any order, and holds until
     * ChunkMade returns.
     *
     * @param count  GROUND_MAX_LAYERS at most
     * @return count * GROUND_SQUARE_BYTES bytes, whose values are not set
     */
    virtual std::span<uint8_t> Squares(uint32_t count) = 0;
    /**
     * @param chunk  its weights and its baked shadow may be anywhere: most often they are in what Squares gave
     */
    virtual void ChunkMade(const GroundChunk& chunk) = 0;
    virtual void ChunkGone(uint32_t number) = 0;
    /**
     * It changes when all that was told is lost, as with a lost device: every living chunk has to be told again.
     */
    virtual uint32_t Generation() const = 0;

    /**
     * Makes a view ready. It may close the pass under way: so before the first draw of the view.
     *
     * @param visible  the numbers of the chunks the view shows, in any order
     * @return those Draw will not draw, for whoever has another way to draw them; good until the next call
     */
    virtual std::span<const uint32_t> Prepare(const GroundView& view, std::span<const uint32_t> visible) = 0;
    /// Draws the chunks of the last Prepare, to the targets of now.
    virtual void Draw() = 0;

    protected:
    ~GroundRenderer() = default;
};
